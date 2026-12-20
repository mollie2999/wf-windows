#ifndef WF_SWF_PATCH_H
#define WF_SWF_PATCH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Applies all World Flipper 0.0.81.81 patches directly to an uncompressed SWF
 * body (including the 8-byte SWF header):
 *   - 4 core fixed-offset patches (ImageScale.Medium, widescreen no-swap,
 *     story portrait & dialogue balloon centering)
 *   - 11 AVM2 bytecode widescreen UI/background fixes in DoABC boot_ffc6
 *   - Optional Reflipped any-beads-* patches when any_beads != 0 (Megaflipped)
 *
 * On success, allocates a new uncompressed SWF buffer into *out_raw / *out_len
 * (caller must free(*out_raw)) and returns 1.
 * On failure, writes a short ASCII error message into err_buf (if non-NULL)
 * and returns 0.
 */
int wf_patch_swf_raw(const uint8_t *src_raw, size_t src_len,
                     int any_beads,
                     uint8_t **out_raw, size_t *out_len,
                     char *err_buf, size_t err_cap);

/*
 * Same as wf_patch_swf_raw(), but takes a CWS-compressed SWF buffer and
 * returns a newly allocated CWS-compressed SWF buffer (caller must free).
 * Compresses at zlib level 6.
 */
int wf_patch_swf_cws(const uint8_t *src_cws, size_t src_len,
                     int any_beads,
                     uint8_t **out_cws, size_t *out_len,
                     char *err_buf, size_t err_cap);

#ifdef __cplusplus
}
#endif

#endif /* WF_SWF_PATCH_H */
