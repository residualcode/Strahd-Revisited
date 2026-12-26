/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009 Dean Beeler, Jerome Fisher
 * Copyright (C) 2011-2026 Dean Beeler, Jerome Fisher, Sergey V. Mikayev
 *
 * Local adaptation documented 2026-12-11. This file uses a subset of
 * c_types.h and c_interface.h from libmt32emu 2.8.6, commit
 * 91d2205eb8f2591d177b257b92e2c75f830508de. It uses local type and member
 * names, declares the complete version-zero report table, and groups
 * the required entry points for dynamic loading.
 * https://github.com/munt/munt/tree/91d2205eb8f2591d177b257b92e2c75f830508de/mt32emu/src/c_interface
 *
 * Distributed without warranty under the GNU LGPL version 2.1 or later.
 * See ../licenses/mt32emu/COPYING.LESSER.txt and COPYING.txt.
 */

#ifndef STRAHD_MUNT_ABI_H
#define STRAHD_MUNT_ABI_H

/* Types for the libmt32emu 2.8.6 C entry points loaded at runtime.
   The AdLib-only build does not need the Munt headers or library. */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

typedef struct mt32emu_data *MuntContext;
typedef const struct mt32emu_data *MuntConstContext;
typedef union { const struct MuntReportV0 *v0; } MuntReport;
typedef enum { MUNT_REPORT_V0=0, MUNT_REPORT_V1, MUNT_REPORT_V2 } MuntReportVersion;
typedef enum { MUNT_FALSE, MUNT_TRUE } MuntBoolean;
/* C API v0, in ABI order. The library probes the version before reading
   extensions and falls back to its own handler for each null callback. */
typedef struct MuntReportV0 {
    MuntReportVersion (*version)(MuntReport);
    void (*debug)(void *,const char *,va_list);
    void (*control_error)(void *);
    void (*pcm_error)(void *);
    void (*lcd)(void *,const char *);
    void (*played)(void *);
    MuntBoolean (*overflow)(void *);
    void (*realtime)(void *,uint8_t);
    void (*reset)(void *);
    void (*reconfigured)(void *);
    void (*reverb_mode)(void *,uint8_t);
    void (*reverb_time)(void *,uint8_t);
    void (*reverb_level)(void *,uint8_t);
    void (*poly_state)(void *,uint8_t);
    void (*program)(void *,uint8_t,const char *,const char *);
} MuntReportV0;
typedef struct {
    const char *control_id, *control_description, *control_sha1;
    const char *pcm_id, *pcm_description, *pcm_sha1;
} MuntRomInfo;

typedef struct {
    uint32_t (*get_library_version_int)(void);
    MuntContext (*create_context)(MuntReport, void *);
    void (*free_context)(MuntContext);
    size_t (*get_machine_ids)(const char **, size_t);
    int (*identify_rom_data)(MuntRomInfo *, const uint8_t *, size_t, const char *);
    int (*add_rom_data)(MuntContext, const uint8_t *, size_t, const char (*)[41]);
    int (*merge_and_add_rom_data)(MuntContext, const uint8_t *, size_t, const char (*)[41],
                                  const uint8_t *, size_t, const char (*)[41]);
    void (*set_stereo_output_samplerate)(MuntContext, double);
    int (*open_synth)(MuntConstContext);
    uint32_t (*get_actual_stereo_output_samplerate)(MuntConstContext);
    void (*play_msg_now)(MuntConstContext, uint32_t);
    void (*play_sysex_now)(MuntConstContext, const uint8_t *, uint32_t);
    void (*render_bit16s)(MuntConstContext, int16_t *, uint32_t);
} MuntApi;

#endif
