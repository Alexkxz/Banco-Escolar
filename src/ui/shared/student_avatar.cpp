#include "student_avatar.h"

#include "../art/art_images.h"
#include "ui_theme.h"

namespace banco_ui {

lv_obj_t *student_avatar_create(lv_obj_t *parent, lv_coord_t size, const lv_img_dsc_t *photo)
{
    lv_obj_t *avatar = lv_obj_create(parent);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, size, size);
    lv_obj_set_style_radius(avatar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(avatar, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(avatar, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(avatar, 2, 0);
    lv_obj_clear_flag(avatar, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_t *image = lv_img_create(avatar);
    if (photo != nullptr && photo->header.w > 0) {
        // Foto cuadrada un poco mas grande que el circulo: la mascara la recorta y el anillo va encima.
        lv_obj_set_style_clip_corner(avatar, true, 0);
        lv_obj_set_style_border_post(avatar, true, 0);
        lv_img_set_src(image, photo);
        lv_img_set_zoom(image, static_cast<uint16_t>(256 * (size + 2) / photo->header.w));
    } else {
        lv_img_set_src(image, &art::avatar_alumno_128);
        lv_img_set_zoom(image, static_cast<uint16_t>(256 * (size - 6) / 128));
    }
    lv_obj_center(image);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    return avatar;
}

} // namespace banco_ui
