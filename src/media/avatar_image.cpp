#include "avatar_image.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <string.h>

#include "../esp_lv_adapter_arduino.h"
#include "../storage/sd_manager.h"
#include "../../lib/lvgl/src/extra/libs/sjpg/tjpgd.h"

namespace {

constexpr size_t MAX_JPEG_BYTES = 64 * 1024;
constexpr size_t JD_POOL_BYTES = 16 * 1024;
constexpr uint16_t MAX_SIDE = 256;

struct LoadCtx {
    uint8_t *jpeg = nullptr;
    size_t capacity = 0;
    size_t size = 0;
    bool overflow = false;
};

bool on_start(void *context, uint64_t file_size)
{
    auto *c = static_cast<LoadCtx *>(context);
    if (file_size == 0 || file_size > MAX_JPEG_BYTES) { c->overflow = true; return false; }
    c->jpeg = static_cast<uint8_t *>(heap_caps_malloc(static_cast<size_t>(file_size), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (c->jpeg == nullptr) return false;
    c->capacity = static_cast<size_t>(file_size);
    return true;
}

bool on_chunk(void *context, const uint8_t *data, size_t length)
{
    auto *c = static_cast<LoadCtx *>(context);
    if (c->size + length > c->capacity) { c->overflow = true; return false; }
    memcpy(c->jpeg + c->size, data, length);
    c->size += length;
    return true;
}

struct DecodeCtx {
    const uint8_t *jpeg;
    size_t size;
    size_t pos;
    uint8_t *pixels;
    uint16_t width;
};

size_t jd_input(JDEC *jd, uint8_t *buf, size_t n)
{
    auto *d = static_cast<DecodeCtx *>(jd->device);
    const size_t left = d->size - d->pos;
    if (n > left) n = left;
    if (buf) memcpy(buf, d->jpeg + d->pos, n);
    d->pos += n;
    return n;
}

int jd_output(JDEC *jd, void *bitmap, JRECT *rect)
{
    auto *d = static_cast<DecodeCtx *>(jd->device);
    const uint8_t *src = static_cast<const uint8_t *>(bitmap);  // RGB888 (JD_FORMAT 0)
    for (uint16_t y = rect->top; y <= rect->bottom; ++y) {
        uint16_t *dst = reinterpret_cast<uint16_t *>(d->pixels) + static_cast<size_t>(y) * d->width + rect->left;
        for (uint16_t x = rect->left; x <= rect->right; ++x, src += 3)
            *dst++ = static_cast<uint16_t>(((src[0] & 0xF8) << 8) | ((src[1] & 0xFC) << 3) | (src[2] >> 3));
    }
    return 1;
}

lv_obj_t *debug_image = nullptr;
AvatarImage debug_avatar;

}  // namespace

void avatar_free(AvatarImage &img)
{
    if (img.pixels) heap_caps_free(img.pixels);
    img = AvatarImage{};
}

bool avatar_load(const char *sd_path, AvatarImage &out, AvatarTiming *timing)
{
    avatar_free(out);
    LoadCtx load;
    const uint32_t t0 = millis();
    uint64_t file_size = 0, streamed = 0;
    const SdFileResult r = sd_manager.streamFile(sd_path, on_start, on_chunk, &load, false, file_size, streamed);
    const uint32_t t1 = millis();
    if (!r.ok() || load.jpeg == nullptr || load.size == 0 || load.size != load.capacity) {
        Serial.printf("[AVATAR] lectura fallida: %s (errno=%d)\n", sd_file_error_name(r.error), r.system_error);
        if (load.jpeg) heap_caps_free(load.jpeg);
        return false;
    }

    void *pool = heap_caps_malloc(JD_POOL_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    JDEC jd;
    DecodeCtx dec{load.jpeg, load.size, 0, nullptr, 0};
    bool ok = false;
    if (pool && jd_prepare(&jd, jd_input, pool, JD_POOL_BYTES, &dec) == JDR_OK &&
        jd.width > 0 && jd.height > 0 && jd.width <= MAX_SIDE && jd.height <= MAX_SIDE) {
        const size_t bytes = static_cast<size_t>(jd.width) * jd.height * 2U;
        uint8_t *px = static_cast<uint8_t *>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (px) {
            dec.pixels = px;
            dec.width = jd.width;
            if (jd_decomp(&jd, jd_output, 0) == JDR_OK) {
                out.pixels = px;
                out.dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
                out.dsc.header.w = jd.width;
                out.dsc.header.h = jd.height;
                out.dsc.data_size = bytes;
                out.dsc.data = px;
                ok = true;
            } else {
                heap_caps_free(px);
            }
        }
    }
    const uint32_t t2 = millis();
    if (pool) heap_caps_free(pool);
    heap_caps_free(load.jpeg);
    if (timing) { timing->read_ms = t1 - t0; timing->decode_ms = t2 - t1; timing->jpeg_bytes = static_cast<unsigned>(load.size); }
    if (!ok) Serial.println("[AVATAR] decodificación fallida (JPEG no válido, muy grande o sin PSRAM).");
    return ok;
}

void avatar_debug_show(const char *sd_path)
{
    if (esp_lv_adapter_lock(1000) != ESP_OK) { Serial.println("[AVATAR] LVGL ocupado."); return; }
    if (debug_image) { lv_obj_del(debug_image); debug_image = nullptr; }
    avatar_free(debug_avatar);
    esp_lv_adapter_unlock();
    if (sd_path == nullptr || *sd_path == '\0') { Serial.println("[AVATAR] quitado."); return; }

    AvatarTiming t;
    AvatarImage img;
    if (!avatar_load(sd_path, img, &t)) return;
    debug_avatar = img;
    if (esp_lv_adapter_lock(1000) != ESP_OK) { avatar_free(debug_avatar); return; }
    debug_image = lv_img_create(lv_layer_top());
    lv_img_set_src(debug_image, &debug_avatar.dsc);
    lv_img_set_zoom(debug_image, 512);  // 2x para verla bien en el panel de 7"
    lv_obj_center(debug_image);
    esp_lv_adapter_unlock();
    Serial.printf("[AVATAR] OK %ux%u, JPEG %u B: lectura %u ms + decodificación %u ms. Quitar: AVATAR HIDE\n",
                  static_cast<unsigned>(debug_avatar.dsc.header.w), static_cast<unsigned>(debug_avatar.dsc.header.h),
                  t.jpeg_bytes, t.read_ms, t.decode_ms);
}
