#include "terminal_capture.h"

#include <Arduino.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include <freertos/task.h>
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
#pragma GCC diagnostic ignored "-Wvolatile"
#include <hal/usb_serial_jtag_ll.h>
#pragma GCC diagnostic warning "-Wvolatile"
#endif

#include "../esp_lv_adapter_arduino.h"
#include "../storage/sd_manager.h"
#include "../media/avatar_image.h"
#include "../data/roster_sd.h"
#include "../storage/storage_manager.h"
#include "../storage/bank_littlefs.h"
#include "sd_file_test.h"
#include "sd_push.h"
#include "storage_bench.h"
#include "../storage/backup_manager.h"
#include "../storage/history_mirror.h"
#include "diag_capture_protocol.h"
#include "activity_purge.h"


namespace {
constexpr uint32_t CAPTURE_PIXELS = diag_capture::IMAGE_WIDTH * diag_capture::IMAGE_HEIGHT;
constexpr uint32_t CAPTURE_BYTES = diag_capture::IMAGE_BYTES;
constexpr uint32_t CAPTURE_TIMEOUT_MS = 2500;
constexpr uint32_t ACK_TIMEOUT_MS = 5000;
constexpr uint32_t RECEIVER_VERIFY_TIMEOUT_MS = 30000;
constexpr uint8_t MAX_CHUNK_RETRIES = terminal_capture_ui::MAX_RETRIES;
constexpr uint8_t MAX_CHUNK_ATTEMPTS = MAX_CHUNK_RETRIES + 1U;
constexpr uint32_t USB_STALL_US = 50000;   // Longest wait for the host inside one loop().
constexpr uint32_t TX_ABANDON_MS = 5000;   // Give up a frame the host stopped reading.

struct SendAttemptMetrics {
    uint16_t polls = 0;
    uint16_t no_space_polls = 0;
    uint16_t space_samples = 0;
    uint16_t max_space = 0;
    uint16_t write_calls = 0;
    uint16_t bytes_accepted = 0;
    uint32_t space_sum = 0;
    uint32_t write_active_us = 0;
    uint32_t poll_gap_sum_us = 0;
    uint32_t poll_gap_max_us = 0;
    uint32_t ack_latency_us = 0;
};
static_assert(sizeof(SendAttemptMetrics) == 32, "DIAG.1 attempt metrics RAM budget changed");

enum class AckReply : uint8_t { NONE, ACK, NAK };
enum class AckFailure : uint8_t { NONE, TIMEOUT, NAK };

enum class State : uint8_t { IDLE, REQUESTED, CAPTURING, READY, TRANSFERRING, FAILED };
enum class TransferPhase : uint8_t { NONE, META, SEND_DATA, WAIT_ACK, END, WAIT_VERIFY, SD_STATUS, CLEANUP };
enum class SdDiagnosticTask : uintptr_t { VERIFY = 1, LARGE = 2, STEP = 3, STEP_WIFI = 4 };
std::atomic<bool> s_sd_diagnostic_task_active{false};
void start_sd_diagnostic_task(SdDiagnosticTask task);

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE s_ui_mux = portMUX_INITIALIZER_UNLOCKED;
volatile State s_state = State::IDLE;
volatile uint8_t s_error_code = 0;
bool s_show_capture_ui = false;
bool s_capture_ui_view_ready = false;
terminal_capture_ui::Snapshot s_ui_snapshot;
lv_timer_t *s_timer = nullptr;
lv_color_t *s_pixels = nullptr;
// Run-length copy of the image (PSRAM). nullptr = send the raw image.
uint8_t *s_comp = nullptr;
uint32_t s_comp_length = 0;
uint32_t s_total_blocks = 0;     // Blocks of the data actually sent (raw or compressed).
uint32_t s_capture_id = 0;
uint32_t s_image_crc = 0;
uint32_t s_capture_started_ms = 0;
uint32_t s_next_capture_id = 1;
uint16_t s_sequence = 0;
uint8_t s_retries = 0;
uint8_t s_line[96] = {};
uint8_t s_line_length = 0;
bool s_line_overflow = false;
bool s_ack_received = false;
bool s_ack_valid = false;
uint32_t s_ack_capture_id = 0;
uint16_t s_ack_sequence = 0;
bool s_busy_response_pending = false;
TransferPhase s_phase = TransferPhase::NONE;
uint32_t s_ack_started_ms = 0;
uint32_t s_block_started_ms = 0;
uint32_t s_last_reply_elapsed_ms = 0;
uint32_t s_last_reply_block_elapsed_ms = 0;
uint32_t s_last_reply_capture_id = 0;
uint16_t s_last_reply_sequence = 0;
uint8_t s_last_reply_retries = 0;
uint8_t s_last_reply_attempt = 0;
AckReply s_last_reply = AckReply::NONE;
AckFailure s_ack_failure = AckFailure::NONE;
bool s_last_reply_matches = false;
bool s_last_reply_in_wait = false;
bool s_ack_timer_pending = false;
bool s_ui_meta_pending = false;
bool s_receiver_verified = false;
bool s_verify_timer_pending = false;
uint32_t s_verify_started_ms = 0;
uint8_t s_packet[diag_capture::HEADER_SIZE + diag_capture::MAX_FRAME_PAYLOAD] = {};
uint32_t s_transfer_started_ms = 0;
uint32_t s_transfer_finished_ms = 0;
uint32_t s_block_send_started_ms = 0;
uint16_t s_metrics_blocks_sent = 0;
uint16_t s_metrics_acks = 0;
uint16_t s_metrics_naks = 0;
uint16_t s_metrics_timeouts = 0;
uint16_t s_metrics_retries = 0;
uint16_t s_metrics_errors = 0;
uint32_t s_metrics_send_ms[terminal_capture_ui::TOTAL_BLOCKS] = {};
uint32_t s_metrics_ack_wait_ms[terminal_capture_ui::TOTAL_BLOCKS] = {};
bool s_metrics_started = false;
bool s_metrics_emitted = false;
bool s_metrics_verified = false;
// Per-attempt timing, only to diagnose a slow or failing capture (24 KB of internal RAM).
#ifndef DIAG1_ATTEMPT_METRICS
#define DIAG1_ATTEMPT_METRICS 0
#endif
#if DIAG1_ATTEMPT_METRICS
SendAttemptMetrics s_attempt_metrics[terminal_capture_ui::TOTAL_BLOCKS][MAX_CHUNK_ATTEMPTS] = {};
SendAttemptMetrics &attempt_slot(uint16_t sequence, uint8_t retry) { return s_attempt_metrics[sequence][retry]; }
#else
SendAttemptMetrics s_attempt_unused; // written and never read
SendAttemptMetrics &attempt_slot(uint16_t, uint8_t) { return s_attempt_unused; }
#endif
uint32_t s_tx_last_poll_us = 0;
uint32_t s_tx_enqueued_us = 0;
bool s_tx_poll_started = false;
size_t s_tx_length = 0;
size_t s_tx_offset = 0;
bool s_failure_report_queued = false;
uint32_t s_tx_progress_ms = 0;

// Sends as much of the pending frame as the host accepts and returns that count.
size_t write_tx_bytes(const uint8_t *data, size_t length)
{
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
    // Native USB: the HWCDC driver loses bytes on 4 KiB frames, so the capture
    // feeds the 64-byte hardware FIFO itself. Pending log text goes out first.
    if (s_tx_offset == 0) Serial.flush();
    size_t sent = 0;
    uint32_t last_progress_us = micros();
    while (sent < length) {
        if (usb_serial_jtag_ll_txfifo_writable()) {
            sent += usb_serial_jtag_ll_write_txfifo(data + sent, length - sent);
            usb_serial_jtag_ll_txfifo_flush();
            last_progress_us = micros();
        } else if (micros() - last_progress_us >= USB_STALL_US) {
            return sent;
        }
    }
    // A frame ending in a full 64-byte packet needs an empty one after it,
    // otherwise the host may hold the data back.
    while (!usb_serial_jtag_ll_txfifo_writable() && micros() - last_progress_us < USB_STALL_US) {}
    usb_serial_jtag_ll_txfifo_flush();
    return sent;
#else
    return Serial.write(data, length);
#endif
}

State get_state()
{
    portENTER_CRITICAL(&s_mux);
    const State state = s_state;
    portEXIT_CRITICAL(&s_mux);
    return state;
}

bool capture_ui_requested()
{
    portENTER_CRITICAL(&s_mux);
    const bool requested = s_show_capture_ui;
    portEXIT_CRITICAL(&s_mux);
    return requested;
}

bool capture_ui_view_ready()
{
    portENTER_CRITICAL(&s_mux);
    const bool ready = s_capture_ui_view_ready;
    portEXIT_CRITICAL(&s_mux);
    return ready;
}

void publish_ui_snapshot(terminal_capture_ui::State state, uint32_t confirmed_blocks,
                         uint16_t expected_sequence, uint8_t retries, uint8_t error_code,
                         bool visible)
{
    if (!capture_ui_requested()) return;
    portENTER_CRITICAL(&s_ui_mux);
    if (terminal_capture_ui::transition_allowed(s_ui_snapshot.state, state)) {
        s_ui_snapshot.state = state;
        s_ui_snapshot.confirmed_blocks = terminal_capture_ui::clamp_confirmed_blocks(confirmed_blocks);
        s_ui_snapshot.expected_sequence = expected_sequence;
        s_ui_snapshot.retries = retries;
        s_ui_snapshot.error_code = error_code;
        s_ui_snapshot.visible = visible;
    }
    portEXIT_CRITICAL(&s_ui_mux);
}

void log_capture_memory_snapshot(const char *stage)
{
    const size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    const size_t psram_largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    Serial.printf("[DIAG1][MEM] %s: interna libre=%u max=%u; PSRAM total=%u libre=%u max=%u\n",
                  stage, static_cast<unsigned>(internal_free), static_cast<unsigned>(internal_largest),
                  static_cast<unsigned>(psram_total), static_cast<unsigned>(psram_free),
                  static_cast<unsigned>(psram_largest));
}

void set_state(State state)
{
    portENTER_CRITICAL(&s_mux);
    s_state = state;
    portEXIT_CRITICAL(&s_mux);
}

void fail(uint8_t code)
{
    portENTER_CRITICAL(&s_mux);
    if (s_state != State::FAILED && s_metrics_started) ++s_metrics_errors;
    s_error_code = code;
    s_state = State::FAILED;
    portEXIT_CRITICAL(&s_mux);
    if (s_metrics_started && s_transfer_finished_ms == 0)
        s_transfer_finished_ms = millis();
    publish_ui_snapshot(terminal_capture_ui::State::ERROR, s_sequence, s_sequence,
                        s_retries, code, true);
}

void emit_transfer_metrics()
{
    if (!s_metrics_started || s_metrics_emitted) return;
    s_metrics_emitted = true;
    const uint32_t finished_ms = s_transfer_finished_ms == 0 ? millis() : s_transfer_finished_ms;
    const uint32_t total_ms = finished_ms - s_transfer_started_ms;
    Serial.printf("DIAG1_FW_METRICS result=%s baud_configured=%lu blocks_sent_attempts=%u "
                  "valid_acks=%u naks=%u ack_timeouts=%u retries=%u errors=%u "
                  "transfer_total_ms=%lu\n",
                  s_metrics_verified ? "verified" : "failed",
                  static_cast<unsigned long>(diag_capture::SERIAL_BAUD_RATE),
                  static_cast<unsigned>(DIAG1_ATTEMPT_METRICS ? s_metrics_blocks_sent : 0), // 0: no ATTEMPT lines
                  static_cast<unsigned>(s_metrics_acks), static_cast<unsigned>(s_metrics_naks),
                  static_cast<unsigned>(s_metrics_timeouts), static_cast<unsigned>(s_metrics_retries),
                  static_cast<unsigned>(s_metrics_errors), static_cast<unsigned long>(total_ms));
    // Only the blocks actually sent: with compression that is ~25 lines instead of 188,
    // and these lines slow down the next capture while the host is not reading them.
    const uint16_t blocks_to_report = s_total_blocks < terminal_capture_ui::TOTAL_BLOCKS
        ? static_cast<uint16_t>(s_total_blocks) : terminal_capture_ui::TOTAL_BLOCKS;
    for (uint16_t sequence = 0; sequence < blocks_to_report; ++sequence) {
        Serial.printf("DIAG1_FW_BLOCK seq=%u send_ms=%lu ack_wait_ms=%lu\n",
                      static_cast<unsigned>(sequence),
                      static_cast<unsigned long>(s_metrics_send_ms[sequence]),
                      static_cast<unsigned long>(s_metrics_ack_wait_ms[sequence]));
#if DIAG1_ATTEMPT_METRICS
        for (uint8_t attempt = 0; attempt < MAX_CHUNK_ATTEMPTS; ++attempt) {
            const SendAttemptMetrics &m = s_attempt_metrics[sequence][attempt];
            if (m.polls == 0 && m.bytes_accepted == 0) continue;
            Serial.printf("DIAG1_FW_ATTEMPT seq=%u retry=%u polls=%u no_space=%u space_samples=%u "
                          "space_avg=%lu space_max=%u write_calls=%u bytes_accepted=%lu "
                          "write_active_us=%lu poll_gap_avg_us=%lu poll_gap_max_us=%lu ack_latency_us=%lu\n",
                          static_cast<unsigned>(sequence), static_cast<unsigned>(attempt),
                          static_cast<unsigned>(m.polls), static_cast<unsigned>(m.no_space_polls),
                          static_cast<unsigned>(m.space_samples),
                          static_cast<unsigned long>(m.space_samples ? m.space_sum / m.space_samples : 0),
                          static_cast<unsigned>(m.max_space), static_cast<unsigned>(m.write_calls),
                          static_cast<unsigned long>(m.bytes_accepted),
                          static_cast<unsigned long>(m.write_active_us),
                          static_cast<unsigned long>(m.polls > 1 ? m.poll_gap_sum_us / (m.polls - 1U) : 0),
                          static_cast<unsigned long>(m.poll_gap_max_us),
                          static_cast<unsigned long>(m.ack_latency_us));
        }
#endif
    }
}

bool send_frame(diag_capture::FrameType type, uint32_t capture_id,
                uint16_t sequence, const uint8_t *payload, uint32_t payload_length,
                uint16_t width = 0, uint16_t height = 0, uint8_t pixel_format = 0)
{
    if (s_tx_length != 0 || payload_length > diag_capture::MAX_FRAME_PAYLOAD ||
        (payload_length != 0 && payload == nullptr)) return false;

    diag_capture::FrameHeader header;
    header.type = type;
    header.capture_id = capture_id;
    header.width = width;
    header.height = height;
    header.pixel_format = pixel_format;
    header.sequence = sequence;
    header.payload_length = payload_length;
    header.payload_crc32 = diag_capture::crc32(payload, payload_length);
    if (!diag_capture::encode_frame_header(header, s_packet)) return false;
    if (payload_length != 0) memcpy(s_packet + diag_capture::HEADER_SIZE, payload, payload_length);

    s_tx_length = diag_capture::HEADER_SIZE + payload_length;
    s_tx_offset = 0;
    s_tx_progress_ms = millis();
    return true;
}

bool send_error(const char *message, uint32_t capture_id = 0)
{
    const uint32_t length = static_cast<uint32_t>(strlen(message));
    return send_frame(diag_capture::FrameType::ERROR, capture_id, 0,
                      reinterpret_cast<const uint8_t *>(message), length);
}

// RLE over 16-bit pixels. Control byte: bit 7 set = run of ((c & 0x7F) + 1)
// copies of the next pixel (2 bytes); clear = (c + 1) literal pixels follow.
// Returns the output size, or 0 if it would not fit in `capacity`.
size_t rle_compress(const uint16_t *src, size_t count, uint8_t *dst, size_t capacity)
{
    size_t out = 0;
    size_t i = 0;
    while (i < count) {
        size_t run = 1;
        while (i + run < count && run < 128 && src[i + run] == src[i]) ++run;
        if (run >= 2) {
            if (out + 3 > capacity) return 0;
            dst[out++] = static_cast<uint8_t>(0x80U | (run - 1U));
            dst[out++] = static_cast<uint8_t>(src[i]);
            dst[out++] = static_cast<uint8_t>(src[i] >> 8U);
            i += run;
            continue;
        }
        size_t end = i + 1;
        while (end < count && end - i < 128 && !(end + 1 < count && src[end] == src[end + 1])) ++end;
        const size_t literal = end - i;
        if (out + 1 + literal * 2 > capacity) return 0;
        dst[out++] = static_cast<uint8_t>(literal - 1U);
        for (size_t k = i; k < end; ++k) {
            dst[out++] = static_cast<uint8_t>(src[k]);
            dst[out++] = static_cast<uint8_t>(src[k] >> 8U);
        }
        i = end;
    }
    return out;
}

const uint8_t *wire_data()
{
    return s_comp != nullptr ? s_comp : reinterpret_cast<const uint8_t *>(s_pixels);
}

uint32_t wire_length()
{
    return s_comp != nullptr ? s_comp_length : CAPTURE_BYTES;
}

uint8_t wire_pixel_format()
{
    return s_comp != nullptr ? diag_capture::PIXEL_FORMAT_RGB565_LE_RLE : diag_capture::PIXEL_FORMAT_RGB565_LE;
}

void cleanup_capture()
{
    if (s_pixels != nullptr) {
        free(s_pixels);
        s_pixels = nullptr;
    }
    if (s_comp != nullptr) {
        heap_caps_free(s_comp);
        s_comp = nullptr;
    }
    s_comp_length = 0;
    s_capture_id = 0;
    s_image_crc = 0;
    s_sequence = 0;
    s_retries = 0;
    s_phase = TransferPhase::NONE;
    s_tx_length = 0;
    s_tx_offset = 0;
    s_ack_timer_pending = false;
    s_failure_report_queued = false;
    s_ack_received = false;
    s_ack_valid = false;
    set_state(State::IDLE);
}

// Carga los datos reales desde la microSD y muestra solo conteos (nunca nombres).
void roster_diagnostic_run()
{
    const uint32_t started = millis();
    if (!roster::load()) {
        Serial.printf("[DATOS] FAIL: %s\n", roster::error());
        return;
    }
    const roster::Roster &data = *roster::data();
    Serial.printf("[DATOS] PASS alumnos=%u mediciones=%u dictados=%u ms=%lu\n",
                  static_cast<unsigned>(data.student_count),
                  static_cast<unsigned>(data.measurement_count),
                  static_cast<unsigned>(data.dictation_count),
                  static_cast<unsigned long>(millis() - started));
    for (size_t i = 0; i < data.student_count; ++i) {
        const roster::StudentData &student = data.students[i];
        unsigned ppm = 0, dictations = 0;
        for (size_t k = 0; k < data.measurement_count; ++k) ppm += student.ppm[k] != roster::NO_DATA;
        for (size_t k = 0; k < data.dictation_count; ++k) dictations += student.errors[k] != roster::NO_DATA;
        Serial.printf("[DATOS] id=%u grado=%u ppm=%u dictados=%u lecturas=%u\n",
                      static_cast<unsigned>(student.id), static_cast<unsigned>(student.grade),
                      ppm, dictations, static_cast<unsigned>(student.reading_count));
    }
    Serial.printf("[DATOS] heap interno libre=%u bloque mayor=%u\n",
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
}


// Mide cuanto tarda una escritura en la flash (LittleFS) con un archivo de prueba.
// No toca cuentas, movimientos ni journal: usa /diag_flash.tmp y lo borra al final.
// Sirve para estudiar el parpadeo de la pantalla durante los guardados.
static void flash_write_probe_run()
{
    if (!storage_manager.isReady()) {
        Serial.println("[FLASH-PROBE] ABORTADO: el almacenamiento no esta listo.");
        return;
    }
    static const char PATH[] = "/diag_flash.tmp";
    static const size_t SIZES[] = {512U, 4096U, 16384U};
    static uint8_t block[1024];
    memset(block, 0x5A, sizeof(block));
    Serial.println("[FLASH-PROBE] INICIO: mira la pantalla durante cada escritura.");
    for (size_t s = 0; s < sizeof(SIZES) / sizeof(SIZES[0]); ++s) {
        delay(1500);
        const uint32_t t0 = micros();
        File f = bank_littlefs.open(PATH, "w");
        if (!f) { Serial.println("[FLASH-PROBE] ABORTADO: no se pudo abrir (montaje de solo lectura?)."); return; }
        const uint32_t t1 = micros();
        size_t left = SIZES[s];
        while (left > 0) {
            const size_t n = left < sizeof(block) ? left : sizeof(block);
            f.write(block, n);
            left -= n;
        }
        const uint32_t t2 = micros();
        f.close();
        const uint32_t t3 = micros();
        Serial.printf("[FLASH-PROBE] %u bytes: abrir=%u us, escribir=%u us, cerrar=%u us, total=%u us\n",
                      static_cast<unsigned>(SIZES[s]), static_cast<unsigned>(t1 - t0),
                      static_cast<unsigned>(t2 - t1), static_cast<unsigned>(t3 - t2),
                      static_cast<unsigned>(t3 - t0));
    }
    delay(1500);
    const uint32_t r0 = micros();
    bank_littlefs.remove(PATH);
    Serial.printf("[FLASH-PROBE] borrar archivo: %u us\n", static_cast<unsigned>(micros() - r0));
    Serial.println("[FLASH-PROBE] FIN: archivo de prueba eliminado.");
}

// Igual que FLASH DIAG PROBE pero escribe en la microSD (bus SPI aparte de la flash interna).
// Sirve para ver si guardar en la tarjeta evita el parpadeo. Usa banco_escolar/diag_sd.dat y lo borra.
static void sd_write_probe_run()
{
    if (!sd_manager.isReady()) {
        Serial.println("[SD-PROBE] ABORTADO: la microSD no esta lista.");
        return;
    }
    static const char PATH[] = "banco_escolar/diag_sd.dat";
    static const size_t SIZES[] = {512U, 4096U, 16384U};
    static uint8_t block[16384];
    memset(block, 0x5A, sizeof(block));
    Serial.println("[SD-PROBE] INICIO: mira la pantalla durante cada escritura.");
    for (size_t s = 0; s < sizeof(SIZES) / sizeof(SIZES[0]); ++s) {
        delay(1500);
        const uint32_t t0 = micros();
        const SdFileResult result = sd_manager.writeFile(PATH, block, SIZES[s], true);
        const uint32_t t1 = micros();
        if (!result.ok()) { Serial.println("[SD-PROBE] ABORTADO: no se pudo escribir en la microSD."); return; }
        Serial.printf("[SD-PROBE] %u bytes: total=%u us\n", static_cast<unsigned>(SIZES[s]),
                      static_cast<unsigned>(t1 - t0));
    }
    delay(1500);
    const uint32_t r0 = micros();
    sd_manager.removeFile(PATH);
    Serial.printf("[SD-PROBE] borrar archivo: %u us\n", static_cast<unsigned>(micros() - r0));
    Serial.println("[SD-PROBE] FIN: archivo de prueba eliminado.");
}

void parse_line(const char *line)
{
    if (strcmp(line, "STORAGE INFO") == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[INFO] ABORTADO: termina primero el diagnostico activo.");
            return;
        }
        storage_info_run();
        return;
    }
    if (strcmp(line, "STORAGE BENCH") == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[BENCH] ABORTADO: termina primero el diagnostico activo.");
            return;
        }
        storage_bench_run();
        return;
    }
    if (strcmp(line, "SD DIAG PROBE") == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[SD-PROBE] ABORTADO: termina primero el diagnostico activo.");
            return;
        }
        sd_write_probe_run();
        return;
    }
    if (strcmp(line, "FLASH DIAG PROBE") == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[FLASH-PROBE] ABORTADO: termina primero el diagnostico activo.");
            return;
        }
        flash_write_probe_run();
        return;
    }
    if (strcmp(line, "SD DIAG INFO") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-INFO] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        sd_file_info_test_run();
        return;
    }

    if (strcmp(line, "SD DIAG LIST") == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[SD-LIST] ABORTADO: termina primero el diagnóstico activo.");
            return;
        }
        sd_file_list_test_run();
        return;
    }

    constexpr char SD_PUSH_PREFIX[] = "SD PUSH ";
    if (strncmp(line, SD_PUSH_PREFIX, sizeof(SD_PUSH_PREFIX) - 1U) == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[PUSH] FALLO: termina primero el diagnóstico o la captura activos.");
            return;
        }
        sd_push_receive(line + sizeof(SD_PUSH_PREFIX) - 1U);
        return;
    }

    if (strcmp(line, "DATOS APARTAR CUENTAS") == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[DATOS] ABORTADO: termina primero el diagnostico activo.");
            return;
        }
        const StorageResult result = storage_manager.archiveTestRecords();
        if (result != StorageResult::STORAGE_OK) {
            Serial.printf("[DATOS] No se apartaron las cuentas (codigo %u).\n", static_cast<unsigned>(result));
            return;
        }
        Serial.println("[DATOS] Cuentas de prueba apartadas en *.prueba; reiniciando.");
        Serial.flush();
        delay(500);
        esp_restart();
    }

    if (activity_purge_command(line)) return;
    if (strcmp(line, "BACKUP NOW") == 0) { backup_run_now(true); return; }
    if (strcmp(line, "BACKUP LIST") == 0) { backup_list(); return; }
    if (strcmp(line, "BACKUP CONFIG") == 0) { backup_config_now(true); return; }
    if (strcmp(line, "HISTORY CHECK") == 0) { history_mirror::verify_all(true); return; }
    if (strcmp(line, "HISTORY DAMAGE TEST") == 0) {
        Serial.println(history_mirror::damage_current_month_for_test() ? "[Historial] PRUEBA: copia del mes dañada a propósito"
                                                                       : "[Historial] PRUEBA: no se pudo dañar");
        return;
    }
    constexpr char BACKUP_DELETE_PREFIX[] = "BACKUP DELETE ";
    if (strncmp(line, BACKUP_DELETE_PREFIX, sizeof(BACKUP_DELETE_PREFIX) - 1U) == 0) {
        backup_delete(line + sizeof(BACKUP_DELETE_PREFIX) - 1U);
        return;
    }
    constexpr char BACKUP_VERIFY_PREFIX[] = "BACKUP VERIFY ";
    if (strncmp(line, BACKUP_VERIFY_PREFIX, sizeof(BACKUP_VERIFY_PREFIX) - 1U) == 0) {
        backup_verify(line + sizeof(BACKUP_VERIFY_PREFIX) - 1U);
        return;
    }

    if (strcmp(line, "DATOS PRUEBA") == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[DATOS] ABORTADO: termina primero el diagnóstico activo.");
            return;
        }
        roster_diagnostic_run();
        return;
    }

    if (strcmp(line, "AVATAR HIDE") == 0) { avatar_debug_show(nullptr); return; }
    constexpr char AVATAR_SHOW_PREFIX[] = "AVATAR SHOW ";
    if (strncmp(line, AVATAR_SHOW_PREFIX, sizeof(AVATAR_SHOW_PREFIX) - 1U) == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[AVATAR] ABORTADO: termina primero el diagnóstico activo.");
            return;
        }
        avatar_debug_show(line + sizeof(AVATAR_SHOW_PREFIX) - 1U);
        return;
    }

    constexpr char SD_DIAG_FILE_PREFIX[] = "SD DIAG FILE ";
    if (strncmp(line, SD_DIAG_FILE_PREFIX, sizeof(SD_DIAG_FILE_PREFIX) - 1U) == 0) {
        if (get_state() != State::IDLE || s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("[SD-FILE] ABORTADO: termina primero el diagnóstico activo.");
            return;
        }
        const char *path = line + sizeof(SD_DIAG_FILE_PREFIX) - 1U;
        if (*path == '\0') {
            Serial.println("[SD-FILE] ABORTADO: indica una ruta dentro de Imagenes/ o panel-maestro/.");
            return;
        }
        sd_file_read_file_test_run(path);
        return;
    }

    if (strcmp(line, "SD DIAG WRITE") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-WRITE] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        sd_file_write_test_run();
        return;
    }

    if (strcmp(line, "SD DIAG VERIFY") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-VERIFY] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        start_sd_diagnostic_task(SdDiagnosticTask::VERIFY);
        return;
    }

    if (strcmp(line, "SD DIAG LARGE") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-LARGE] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        start_sd_diagnostic_task(SdDiagnosticTask::LARGE);
        return;
    }

    if (strcmp(line, "SD DIAG STEP WIFI") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-STEP] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        start_sd_diagnostic_task(SdDiagnosticTask::STEP_WIFI);
        return;
    }

    if (strcmp(line, "SD DIAG STEP") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-STEP] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        start_sd_diagnostic_task(SdDiagnosticTask::STEP);
        return;
    }

    if (strcmp(line, "SD DIAG READ") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-READ] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        sd_file_read_test_run();
        return;
    }

    if (strcmp(line, "SD DIAG TEST") == 0) {
        if (get_state() != State::IDLE) {
            Serial.println("[SD-DIAG] ABORTADO: termina primero la captura DIAG.1 en curso.");
            return;
        }
        sd_file_test_run();
        return;
    }

    if (strcmp(line, diag_capture::REQUEST_LINE) == 0) {
        if (s_sd_diagnostic_task_active.load(std::memory_order_acquire)) {
            Serial.println("DIAG.1 ABORTADO: termina primero el diagnóstico avanzado de microSD.");
            return;
        }
        const bool show_progress = false;
        if (!terminal_capture_request(show_progress)) s_busy_response_pending = true;
        return;
    }

    unsigned long verified_capture_id = 0;
    unsigned long verified_checksum = 0;
    if (sscanf(line, "DIAG1 VERIFIED %8lx %8lx", &verified_capture_id, &verified_checksum) == 2) {
        if (get_state() == State::TRANSFERRING && s_phase == TransferPhase::WAIT_VERIFY &&
            static_cast<uint32_t>(verified_capture_id) == s_capture_id &&
            static_cast<uint32_t>(verified_checksum) == s_image_crc) {
            s_receiver_verified = true;
        }
        return;
    }

    unsigned long capture_id = 0;
    unsigned sequence = 0;
    if (sscanf(line, "DIAG1 ACK %8lx %u", &capture_id, &sequence) == 2 ||
        sscanf(line, "DIAG1 NAK %8lx %u", &capture_id, &sequence) == 2) {
        const bool is_ack = strncmp(line, "DIAG1 ACK ", 10) == 0;
        if (sequence <= UINT16_MAX && get_state() == State::TRANSFERRING) {
            const uint32_t now = millis();
            s_last_reply_in_wait = s_phase == TransferPhase::WAIT_ACK;
            s_last_reply = is_ack ? AckReply::ACK : AckReply::NAK;
            s_last_reply_capture_id = static_cast<uint32_t>(capture_id);
            s_last_reply_sequence = static_cast<uint16_t>(sequence);
            s_last_reply_retries = s_retries;
            s_last_reply_attempt = static_cast<uint8_t>(s_retries + (s_last_reply_in_wait ? 1U : 0U));
            s_last_reply_matches = s_last_reply_in_wait &&
                                   s_last_reply_capture_id == s_capture_id &&
                                   s_last_reply_sequence == s_sequence;
            s_last_reply_elapsed_ms = s_ack_timer_pending ? 0 : now - s_ack_started_ms;
            s_last_reply_block_elapsed_ms = s_block_started_ms == 0 ? 0 : now - s_block_started_ms;
            if (s_last_reply_in_wait) {
                s_ack_capture_id = static_cast<uint32_t>(capture_id);
                s_ack_sequence = static_cast<uint16_t>(sequence);
                s_ack_valid = is_ack;
                s_ack_received = true;
                if (is_ack && s_last_reply_matches && s_sequence < terminal_capture_ui::TOTAL_BLOCKS &&
                    s_retries < MAX_CHUNK_ATTEMPTS) {
                    attempt_slot(s_sequence, s_retries).ack_latency_us = micros() - s_tx_enqueued_us;
                }
            }
        }
    }
}

void read_serial_lines()
{
    while (Serial.available() > 0) {
        const int value = Serial.read();
        if (value < 0) break;
        const char ch = static_cast<char>(value);
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (!s_line_overflow && s_line_length > 0) {
                s_line[s_line_length] = 0;
                parse_line(reinterpret_cast<const char *>(s_line));
            }
            s_line_length = 0;
            s_line_overflow = false;
        } else if (!s_line_overflow) {
            if (s_line_length + 1 < sizeof(s_line)) s_line[s_line_length++] = static_cast<uint8_t>(ch);
            else s_line_overflow = true;
        }
    }
}

void sd_diagnostic_task(void *argument)
{
    const SdDiagnosticTask task = static_cast<SdDiagnosticTask>(reinterpret_cast<uintptr_t>(argument));
    if (task == SdDiagnosticTask::VERIFY) sd_file_verify_test_run();
    else if (task == SdDiagnosticTask::STEP) sd_file_step_test_run();
    else if (task == SdDiagnosticTask::STEP_WIFI) sd_file_step_test_run(true);
    else sd_file_large_test_run();
    s_sd_diagnostic_task_active.store(false, std::memory_order_release);
    vTaskDelete(nullptr);
}

void start_sd_diagnostic_task(SdDiagnosticTask task)
{
    bool expected = false;
    if (!s_sd_diagnostic_task_active.compare_exchange_strong(expected, true,
                                                             std::memory_order_acq_rel)) {
        Serial.println("[SD-DIAG] ABORTADO: ya hay una prueba avanzada en curso.");
        return;
    }
    if (xTaskCreate(sd_diagnostic_task, "sd_diag", 8192,
                    reinterpret_cast<void *>(static_cast<uintptr_t>(task)), 1, nullptr) != pdPASS) {
        Serial.printf("[SD-DIAG] Sin memoria para tarea de 8 KiB (interna libre=%u, bloque mayor=%u). Se ejecuta en el hilo principal; la pantalla puede congelarse unos minutos.\n",
                      static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                      static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
        if (task == SdDiagnosticTask::VERIFY) sd_file_verify_test_run();
        else if (task == SdDiagnosticTask::STEP) sd_file_step_test_run();
        else if (task == SdDiagnosticTask::STEP_WIFI) sd_file_step_test_run(true);
        else sd_file_large_test_run();
        s_sd_diagnostic_task_active.store(false, std::memory_order_release);
        return;
    }
    Serial.println("[SD-DIAG] Tarea manual iniciada en segundo plano.");
}

void capture_timer_cb(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    const State state = get_state();
    if (state == State::REQUESTED) {
        log_capture_memory_snapshot("antes de preparar captura");
        const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        const size_t psram_largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (psram_total == 0) {
            Serial.println("[DIAG1][MEM] Captura cancelada: PSRAM no disponible");
            fail(1);
            return;
        }
        if (psram_largest < CAPTURE_BYTES) {
            Serial.printf("[DIAG1][MEM] Captura cancelada: bloque PSRAM máximo %u; se requieren %u bytes para la imagen\n",
                          static_cast<unsigned>(psram_largest), static_cast<unsigned>(CAPTURE_BYTES));
            fail(8);
            return;
        }

        s_pixels = static_cast<lv_color_t *>(heap_caps_malloc(CAPTURE_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        Serial.printf("[DIAG1][MEM] Reserva de imagen (%u bytes): %s (%p)\n",
                      static_cast<unsigned>(CAPTURE_BYTES), s_pixels != nullptr ? "OK" : "FALLO", s_pixels);
        log_capture_memory_snapshot("después de reservar imagen");
        if (s_pixels == nullptr) {
            fail(8);
            return;
        }
        const esp_err_t capture_begin_result = esp_lv_adapter_capture_begin(s_pixels, CAPTURE_PIXELS);
        if (capture_begin_result != ESP_OK) {
            Serial.printf("[DIAG1][MEM] Preparación de captura cancelada: %s (%d)\n",
                          esp_err_to_name(capture_begin_result), static_cast<int>(capture_begin_result));
            heap_caps_free(s_pixels);
            s_pixels = nullptr;
            fail(capture_begin_result == ESP_ERR_NO_MEM ? 9 : 2);
            return;
        }
        s_capture_started_ms = millis();
        set_state(State::CAPTURING);
        lv_obj_invalidate(lv_scr_act());
        // This timer runs inside LVGL's locked task. Render the invalidated
        // screen now so every captured rectangle belongs to one LVGL refresh
        // cycle; the flush callback still performs the normal LCD submission.
        lv_refr_now(nullptr);
        if (esp_lv_adapter_capture_is_complete()) {
            esp_lv_adapter_capture_cancel();
            set_state(State::READY);
            publish_ui_snapshot(terminal_capture_ui::State::PREPARING, 0, 0, 0, 0, true);
        }
        return;
    }

    if (state != State::CAPTURING) return;
    if (esp_lv_adapter_capture_is_complete()) {
        esp_lv_adapter_capture_cancel();
        set_state(State::READY);
        publish_ui_snapshot(terminal_capture_ui::State::PREPARING, 0, 0, 0, 0, true);
    } else if (static_cast<uint32_t>(millis() - s_capture_started_ms) >= CAPTURE_TIMEOUT_MS) {
        esp_lv_adapter_capture_cancel();
        fail(3);
    }
}

void begin_transfer()
{
    s_capture_id = s_next_capture_id++;
    if (s_next_capture_id == 0) s_next_capture_id = 1;
    s_image_crc = diag_capture::crc32(reinterpret_cast<const uint8_t *>(s_pixels), CAPTURE_BYTES);
    // Compress; if memory is short or the image does not shrink, send it raw.
    s_comp_length = 0;
    const size_t comp_capacity = CAPTURE_BYTES + CAPTURE_BYTES / 64U + 16U;
    s_comp = static_cast<uint8_t *>(heap_caps_malloc(comp_capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (s_comp != nullptr) {
        const uint32_t compress_started_ms = millis();
        const size_t size = rle_compress(reinterpret_cast<const uint16_t *>(s_pixels), CAPTURE_PIXELS,
                                         s_comp, comp_capacity);
        if (size != 0 && size < CAPTURE_BYTES) {
            s_comp_length = static_cast<uint32_t>(size);
            Serial.printf("[DIAG1] RLE: %u de %u bytes en %lu ms\n", static_cast<unsigned>(size),
                          static_cast<unsigned>(CAPTURE_BYTES),
                          static_cast<unsigned long>(millis() - compress_started_ms));
        } else {
            heap_caps_free(s_comp);
            s_comp = nullptr;
        }
    }
    s_total_blocks = (wire_length() + diag_capture::MAX_FRAME_PAYLOAD - 1U) / diag_capture::MAX_FRAME_PAYLOAD;
    s_sequence = 0;
    s_retries = 0;
    s_phase = TransferPhase::META;
    s_ui_meta_pending = false;
    s_receiver_verified = false;
    s_verify_timer_pending = false;
    s_transfer_started_ms = millis();
    s_transfer_finished_ms = 0;
    s_block_send_started_ms = 0;
    s_metrics_blocks_sent = 0;
    s_metrics_acks = 0;
    s_metrics_naks = 0;
    s_metrics_timeouts = 0;
    s_metrics_retries = 0;
    s_metrics_errors = 0;
    memset(s_metrics_send_ms, 0, sizeof(s_metrics_send_ms));
    memset(s_metrics_ack_wait_ms, 0, sizeof(s_metrics_ack_wait_ms));
#if DIAG1_ATTEMPT_METRICS
    memset(s_attempt_metrics, 0, sizeof(s_attempt_metrics));
#endif
    s_tx_poll_started = false;
    s_metrics_started = true;
    s_metrics_emitted = false;
    s_metrics_verified = false;
    publish_ui_snapshot(terminal_capture_ui::State::PREPARING, 0, 0, 0, 0, true);
    set_state(State::TRANSFERRING);
}

void send_meta()
{
    uint8_t metadata[12];
    const uint32_t length = CAPTURE_BYTES;
    metadata[0] = static_cast<uint8_t>(length);
    metadata[1] = static_cast<uint8_t>(length >> 8U);
    metadata[2] = static_cast<uint8_t>(length >> 16U);
    metadata[3] = static_cast<uint8_t>(length >> 24U);
    metadata[4] = static_cast<uint8_t>(s_image_crc);
    metadata[5] = static_cast<uint8_t>(s_image_crc >> 8U);
    metadata[6] = static_cast<uint8_t>(s_image_crc >> 16U);
    metadata[7] = static_cast<uint8_t>(s_image_crc >> 24U);
    metadata[8] = static_cast<uint8_t>(s_comp_length);
    metadata[9] = static_cast<uint8_t>(s_comp_length >> 8U);
    metadata[10] = static_cast<uint8_t>(s_comp_length >> 16U);
    metadata[11] = static_cast<uint8_t>(s_comp_length >> 24U);
    // Compressed: 12-byte metadata (raw length, raw CRC32, compressed length).
    if (!send_frame(diag_capture::FrameType::META, s_capture_id, 0, metadata,
                    s_comp != nullptr ? sizeof(metadata) : 8U,
                    diag_capture::IMAGE_WIDTH, diag_capture::IMAGE_HEIGHT, wire_pixel_format())) {
        fail(4);
        return;
    }
    s_phase = TransferPhase::SEND_DATA;
    s_ui_meta_pending = true;
}

void send_chunk()
{
    const uint32_t offset = static_cast<uint32_t>(s_sequence) * diag_capture::MAX_FRAME_PAYLOAD;
    const uint32_t total = wire_length();
    const uint32_t length = (total - offset > diag_capture::MAX_FRAME_PAYLOAD)
        ? diag_capture::MAX_FRAME_PAYLOAD : total - offset;
    if (!send_frame(diag_capture::FrameType::DATA, s_capture_id, s_sequence,
                    wire_data() + offset, length,
                    diag_capture::IMAGE_WIDTH, diag_capture::IMAGE_HEIGHT, wire_pixel_format())) {
        fail(5);
        return;
    }
    ++s_metrics_blocks_sent;
    s_tx_poll_started = false;
    s_block_send_started_ms = millis();
    if (s_retries == 0) {
        s_block_started_ms = 0;
        s_last_reply_elapsed_ms = 0;
        s_last_reply_block_elapsed_ms = 0;
        s_last_reply_capture_id = 0;
        s_last_reply_sequence = 0;
        s_last_reply_retries = 0;
        s_last_reply_attempt = 0;
        s_last_reply = AckReply::NONE;
        s_last_reply_matches = false;
        s_last_reply_in_wait = false;
        s_ack_failure = AckFailure::NONE;
    }
    s_ack_received = false;
    s_ack_timer_pending = true;
    s_phase = TransferPhase::WAIT_ACK;
}

void retry_or_fail(AckFailure failure)
{
    if (failure == AckFailure::NAK) ++s_metrics_naks;
    else if (failure == AckFailure::TIMEOUT) {
        ++s_metrics_timeouts;
        if (s_sequence < terminal_capture_ui::TOTAL_BLOCKS && !s_ack_timer_pending)
            s_metrics_ack_wait_ms[s_sequence] += millis() - s_ack_started_ms;
    }
    if (s_retries < MAX_CHUNK_RETRIES) {
        ++s_metrics_retries;
        ++s_retries;
        s_phase = TransferPhase::SEND_DATA;
        publish_ui_snapshot(terminal_capture_ui::State::RETRYING, s_sequence,
                            s_sequence, s_retries, 0, true);
    } else {
        s_ack_failure = failure;
        fail(6);
    }
}

void format_ack_failure(char *output, size_t output_size)
{
    const char *failure = s_ack_failure == AckFailure::NAK ? "NAK" : "TIMEOUT";
    const char *reply = s_last_reply == AckReply::ACK ? "ACK" :
                        s_last_reply == AckReply::NAK ? "NAK" : "NONE";
    const uint32_t now = millis();
    const uint32_t block_elapsed = s_block_started_ms == 0 ? 0 : now - s_block_started_ms;
    const uint32_t attempt_elapsed = s_ack_timer_pending ? 0 : now - s_ack_started_ms;
    const unsigned reply_attempt = static_cast<unsigned>(s_last_reply_attempt);
    snprintf(output, output_size,
             "ACK_TIMEOUT_OR_RETRY_LIMIT id=%08lX seq=%u retries=%u cause=%s "
             "reply=%s reply_id=%08lX reply_seq=%u match=%u reply_wait=%u reply_attempt=%u "
             "reply_wait_ms=%lu reply_block_ms=%lu final_wait_ms=%lu block_ms=%lu",
             static_cast<unsigned long>(s_capture_id), static_cast<unsigned>(s_sequence),
             static_cast<unsigned>(s_retries), failure, reply,
             static_cast<unsigned long>(s_last_reply_capture_id),
             static_cast<unsigned>(s_last_reply_sequence), s_last_reply_matches ? 1U : 0U,
             s_last_reply_in_wait ? 1U : 0U, reply_attempt,
             static_cast<unsigned long>(s_last_reply_elapsed_ms),
             static_cast<unsigned long>(s_last_reply_block_elapsed_ms),
             static_cast<unsigned long>(attempt_elapsed), static_cast<unsigned long>(block_elapsed));
}

void send_end()
{
    uint8_t summary[8];
    const uint32_t length = CAPTURE_BYTES;
    summary[0] = static_cast<uint8_t>(length);
    summary[1] = static_cast<uint8_t>(length >> 8U);
    summary[2] = static_cast<uint8_t>(length >> 16U);
    summary[3] = static_cast<uint8_t>(length >> 24U);
    summary[4] = static_cast<uint8_t>(s_image_crc);
    summary[5] = static_cast<uint8_t>(s_image_crc >> 8U);
    summary[6] = static_cast<uint8_t>(s_image_crc >> 16U);
    summary[7] = static_cast<uint8_t>(s_image_crc >> 24U);
    if (!send_frame(diag_capture::FrameType::END, s_capture_id, s_sequence,
                    summary, sizeof(summary), diag_capture::IMAGE_WIDTH,
                    diag_capture::IMAGE_HEIGHT, wire_pixel_format())) {
        fail(7);
        return;
    }
    s_receiver_verified = false;
    s_verify_timer_pending = true;
    s_phase = TransferPhase::WAIT_VERIFY;
}

const char *sd_capture_status()
{
    return sd_manager.isReady()
        ? "SD disponible; guardado de captura aún no implementado"
        : "SD no disponible";
}

void send_sd_status()
{
    const char *message = sd_capture_status();
    send_frame(diag_capture::FrameType::STATUS, s_capture_id, 0,
               reinterpret_cast<const uint8_t *>(message), static_cast<uint32_t>(strlen(message)));
    s_phase = TransferPhase::CLEANUP;
}
} // namespace

bool terminal_capture_init()
{
    s_next_capture_id = esp_random();
    if (s_next_capture_id == 0) s_next_capture_id = 1;
    s_timer = lv_timer_create(capture_timer_cb, 20, nullptr);
    return s_timer != nullptr;
}

bool terminal_capture_request(bool show_ui)
{
    bool accepted = false;
    portENTER_CRITICAL(&s_mux);
    if (s_state == State::IDLE) {
        s_state = State::REQUESTED;
        s_show_capture_ui = show_ui;
        s_capture_ui_view_ready = !show_ui;
        accepted = true;
    }
    portEXIT_CRITICAL(&s_mux);
    if (accepted && show_ui) {
        // Forget the previous result, otherwise the new progress is rejected.
        portENTER_CRITICAL(&s_ui_mux);
        s_ui_snapshot = terminal_capture_ui::Snapshot{};
        portEXIT_CRITICAL(&s_ui_mux);
        publish_ui_snapshot(terminal_capture_ui::State::PREPARING, 0, 0, 0, 0, false);
    }
    return accepted;
}

bool terminal_capture_get_ui_snapshot(terminal_capture_ui::Snapshot *snapshot)
{
    if (snapshot == nullptr) return false;
    portENTER_CRITICAL(&s_ui_mux);
    *snapshot = s_ui_snapshot;
    portEXIT_CRITICAL(&s_ui_mux);
    return snapshot->visible;
}

void terminal_capture_ui_view_ready()
{
    portENTER_CRITICAL(&s_mux);
    if (s_show_capture_ui) s_capture_ui_view_ready = true;
    portEXIT_CRITICAL(&s_mux);
}

void terminal_capture_ui_dismiss()
{
    portENTER_CRITICAL(&s_mux);
    s_show_capture_ui = false;
    s_capture_ui_view_ready = false;
    portEXIT_CRITICAL(&s_mux);
    portENTER_CRITICAL(&s_ui_mux);
    s_ui_snapshot = terminal_capture_ui::Snapshot{};
    portEXIT_CRITICAL(&s_ui_mux);
}

bool terminal_capture_busy()
{
    return get_state() != State::IDLE;
}

void terminal_capture_poll()
{
    const uint32_t poll_started_us = micros();
    read_serial_lines();

    // Send from loop(); the LVGL flush callback never performs protocol I/O.
    // The whole pending frame goes to write_tx_bytes(). Do not gate it on
    // availableForWrite(): on native USB (HWCDC) a full TX buffer only resumes
    // draining on write().
    if (s_tx_offset < s_tx_length) {
        if (s_phase == TransferPhase::WAIT_ACK && s_sequence < terminal_capture_ui::TOTAL_BLOCKS &&
            s_retries < MAX_CHUNK_ATTEMPTS) {
            SendAttemptMetrics &m = attempt_slot(s_sequence, s_retries);
            if (s_tx_poll_started) {
                const uint32_t gap = poll_started_us - s_tx_last_poll_us;
                m.poll_gap_sum_us += gap;
                if (gap > m.poll_gap_max_us) m.poll_gap_max_us = gap;
            }
            s_tx_last_poll_us = poll_started_us;
            s_tx_poll_started = true;
            ++m.polls;
        }
        const int available = Serial.availableForWrite();
        if (available <= 0) {
            if (s_phase == TransferPhase::WAIT_ACK && s_sequence < terminal_capture_ui::TOTAL_BLOCKS &&
                s_retries < MAX_CHUNK_ATTEMPTS)
                ++attempt_slot(s_sequence, s_retries).no_space_polls;
        }
        SendAttemptMetrics *attempt_metrics = nullptr;
        if (s_phase == TransferPhase::WAIT_ACK && s_sequence < terminal_capture_ui::TOTAL_BLOCKS &&
            s_retries < MAX_CHUNK_ATTEMPTS) {
            attempt_metrics = &attempt_slot(s_sequence, s_retries);
            ++attempt_metrics->space_samples;
            attempt_metrics->space_sum += static_cast<uint32_t>(available);
            if (available > attempt_metrics->max_space)
                attempt_metrics->max_space = static_cast<uint16_t>(available > UINT16_MAX ? UINT16_MAX : available);
            ++attempt_metrics->write_calls;
        }
        const size_t count = s_tx_length - s_tx_offset;
        const uint32_t write_started_us = micros();
        const size_t written = write_tx_bytes(s_packet + s_tx_offset, count);
        if (written != 0) {
            s_tx_progress_ms = millis();
        } else if (static_cast<uint32_t>(millis() - s_tx_progress_ms) >= TX_ABANDON_MS) {
            s_tx_length = 0;
            s_tx_offset = 0;
            if (s_failure_report_queued || get_state() == State::FAILED) {
                emit_transfer_metrics();
                cleanup_capture();
            } else if (get_state() != State::IDLE) {
                fail(4);
            }
            return;
        }
        if (attempt_metrics != nullptr) {
            attempt_metrics->write_active_us += micros() - write_started_us;
            attempt_metrics->bytes_accepted = static_cast<uint16_t>(attempt_metrics->bytes_accepted + written);
        }
        s_tx_offset += written;
        if (s_tx_offset < s_tx_length) return;
        s_tx_length = 0;
        s_tx_offset = 0;
        if (s_ack_timer_pending) {
            const uint32_t now = millis();
            if (s_sequence < terminal_capture_ui::TOTAL_BLOCKS && s_block_send_started_ms != 0)
                s_metrics_send_ms[s_sequence] += now - s_block_send_started_ms;
            if (s_retries == 0) s_block_started_ms = now;
            s_ack_started_ms = now;
            s_tx_enqueued_us = micros();
            s_ack_timer_pending = false;
        }
        if (s_ui_meta_pending) {
            s_ui_meta_pending = false;
            publish_ui_snapshot(terminal_capture_ui::State::SENDING, 0, 0, 0, 0, true);
        }
        if (s_verify_timer_pending) {
            s_verify_started_ms = millis();
            s_verify_timer_pending = false;
        }
        if (s_failure_report_queued) {
            emit_transfer_metrics();
            cleanup_capture();
            return;
        }
        // Give the main loop and LVGL task a scheduling point between frames.
        return;
    }

    if (s_failure_report_queued) {
        emit_transfer_metrics();
        cleanup_capture();
        return;
    }

    if (s_busy_response_pending) {
        if (send_error("BUSY: solicitud de captura en curso"))
            s_busy_response_pending = false;
        return;
    }

    State state = get_state();
    if (state == State::FAILED) {
        static const char *const errors[] = {
            "ERROR", "NO_PSRAM_MEMORY", "CAPTURE_START_FAILED", "CAPTURE_TIMEOUT",
            "SERIAL_WRITE_FAILED", "CHUNK_WRITE_FAILED", "ACK_TIMEOUT_OR_RETRY_LIMIT",
            "END_WRITE_FAILED", "CAPTURE_IMAGE_ALLOCATION_FAILED", "CAPTURE_COVERAGE_ALLOCATION_FAILED",
            "RECEIVER_VERIFY_TIMEOUT"
        };
        const uint8_t code = s_error_code;
        if (code == 6) {
            char diagnostic[256];
            format_ack_failure(diagnostic, sizeof(diagnostic));
            s_failure_report_queued = send_error(diagnostic, s_capture_id);
        } else {
            s_failure_report_queued = send_error(
                code < sizeof(errors) / sizeof(errors[0]) ? errors[code] : "CAPTURE_FAILED", s_capture_id);
        }
        if (!s_failure_report_queued) {
            emit_transfer_metrics();
            cleanup_capture();
        }
        return;
    }
    if (state == State::READY) {
        if (capture_ui_requested() && !capture_ui_view_ready()) return;
        begin_transfer();
    }
    if (get_state() != State::TRANSFERRING) return;

    switch (s_phase) {
        case TransferPhase::META:
            send_meta();
            break;
        case TransferPhase::SEND_DATA:
            send_chunk();
            break;
        case TransferPhase::WAIT_ACK:
            if (s_ack_received && s_ack_capture_id == s_capture_id && s_ack_sequence == s_sequence) {
                s_ack_received = false;
                if (s_ack_valid) {
                    ++s_metrics_acks;
                    if (s_sequence < terminal_capture_ui::TOTAL_BLOCKS)
                        s_metrics_ack_wait_ms[s_sequence] += millis() - s_ack_started_ms;
                    ++s_sequence;
                    s_retries = 0;
                    const bool all_blocks_confirmed = s_sequence >= s_total_blocks;
                    s_phase = all_blocks_confirmed ? TransferPhase::END : TransferPhase::SEND_DATA;
                    publish_ui_snapshot(all_blocks_confirmed ? terminal_capture_ui::State::VERIFYING :
                                                               terminal_capture_ui::State::SENDING,
                                        s_sequence, s_sequence, 0, 0, true);
                } else {
                    if (s_sequence < terminal_capture_ui::TOTAL_BLOCKS)
                        s_metrics_ack_wait_ms[s_sequence] += millis() - s_ack_started_ms;
                    retry_or_fail(AckFailure::NAK);
                }
            } else if (!s_ack_timer_pending &&
                       static_cast<uint32_t>(millis() - s_ack_started_ms) >= ACK_TIMEOUT_MS) {
                retry_or_fail(AckFailure::TIMEOUT);
            }
            break;
        case TransferPhase::END:
            send_end();
            break;
        case TransferPhase::WAIT_VERIFY:
            if (s_receiver_verified) {
                s_metrics_verified = true;
                s_transfer_finished_ms = millis();
                s_phase = TransferPhase::SD_STATUS;
                publish_ui_snapshot(terminal_capture_ui::State::RECEIVED,
                                    terminal_capture_ui::TOTAL_BLOCKS,
                                    terminal_capture_ui::TOTAL_BLOCKS, 0, 0, true);
            } else if (!s_verify_timer_pending &&
                       static_cast<uint32_t>(millis() - s_verify_started_ms) >= RECEIVER_VERIFY_TIMEOUT_MS) {
                fail(10);
            }
            break;
        case TransferPhase::SD_STATUS:
            send_sd_status();
            break;
        case TransferPhase::CLEANUP:
            emit_transfer_metrics();
            cleanup_capture();
            break;
        case TransferPhase::NONE:
            fail(7);
            break;
    }
}
