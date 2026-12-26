#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#elif !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif
#include "roland.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "munt_abi.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MIN_MUNT_VERSION = 0x020806, MAX_MACHINES = 64, MAX_SYSEX = 1024 };

typedef struct {
    uint8_t *data;
    size_t size;
    bool legacy;
} RomImage;

struct RolandMusic {
    SDL_SharedObject *library;
    MuntApi api;
    MuntContext synth;
    RomImage control, pcm;
    char description[96];
    XmidiClock clock;
    unsigned rate;
    uint16_t note_channels;
};

static MuntReportVersion report_version(MuntReport report) {
    (void)report;
    return MUNT_REPORT_V0;
}

static void report_debug(void *context,const char *format,va_list args) {
    (void)context;
    /* Munt RhythmPart::noteOn reports an OFF or unavailable ROM timbre
       here. Preserve every MIDI byte and all unrelated diagnostics. */
    char message[1024];
    vsnprintf(message,sizeof message,format,args);
    static const char prefix[]="Rhythm: Attempted to play unmapped key ";
    if (!strncmp(message,prefix,sizeof prefix-1))
        SDL_LogDebug(SDL_LOG_CATEGORY_AUDIO,"%s",message);
    else fprintf(stderr,"Munt: %s\n",message);
}

static const MuntReportV0 reports={.version=report_version,.debug=report_debug};

static bool bind_munt(MuntApi *api, SDL_SharedObject *library) {
#define LOAD(name, result, ...) \
    api->name = (result (*)(__VA_ARGS__))SDL_LoadFunction(library, "mt32emu_" #name); \
    if (!api->name) return false
    LOAD(get_library_version_int, uint32_t, void);
    unsigned version = api->get_library_version_int();
    if (version < MIN_MUNT_VERSION || version >> 16 != MIN_MUNT_VERSION >> 16) return false;
    LOAD(create_context, MuntContext, MuntReport, void *);
    LOAD(free_context, void, MuntContext);
    LOAD(get_machine_ids, size_t, const char **, size_t);
    LOAD(identify_rom_data, int, MuntRomInfo *, const uint8_t *, size_t, const char *);
    LOAD(add_rom_data, int, MuntContext, const uint8_t *, size_t, const char (*)[41]);
    LOAD(set_stereo_output_samplerate, void, MuntContext, double);
    LOAD(open_synth, int, MuntConstContext);
    LOAD(get_actual_stereo_output_samplerate, uint32_t, MuntConstContext);
    LOAD(play_msg_now, void, MuntConstContext, uint32_t);
    LOAD(play_sysex_now, void, MuntConstContext, const uint8_t *, uint32_t);
    LOAD(render_bit16s, void, MuntConstContext, int16_t *, uint32_t);
#undef LOAD
    api->merge_and_add_rom_data = (int (*)(MuntContext, const uint8_t *, size_t, const char (*)[41],
                                           const uint8_t *, size_t, const char (*)[41]))
        SDL_LoadFunction(library, "mt32emu_merge_and_add_rom_data");
    return true;
}

/* Only a configured binary or a known location relative to this installation.
   Once a candidate exists, a loader failure must be visible to the user. */
static SDL_SharedObject *open_library(const char *library) {
    if (library && *library) {
        if (!strchr(library, '/') && !strchr(library, '\\')) return NULL;
        return SDL_LoadObject(library);
    }
    static const char *names[] = {
#if defined(_WIN32)
        "mt32emu-2.dll",
#elif defined(__APPLE__)
        "libmt32emu.dylib", "../Frameworks/libmt32emu.dylib", "../../../libmt32emu.dylib",
#else
        "libmt32emu.so.2",
#endif
    };
    const char *base = SDL_GetBasePath();
    if (!base) return NULL;
    for (unsigned i = 0; i < sizeof(names)/sizeof(*names); ++i) {
#ifdef __APPLE__
        if (i && !strstr(base, ".app/Contents/Resources/")) break;
#endif
        char path[8192];
        int n = snprintf(path, sizeof(path), "%s%s", base, names[i]);
        SDL_PathInfo info;
        if (n > 0 && (size_t)n < sizeof(path) && SDL_GetPathInfo(path, &info))
            return info.type == SDL_PATHTYPE_FILE ? SDL_LoadObject(path) : NULL;
    }
    return NULL;
}

enum { ROM_LIMIT = 128, ROM_BYTES = 16*1024*1024, DIRECTORY_LIMIT = 512 };
typedef struct {
    RomImage files[ROM_LIMIT];
    unsigned count, entries, bytes;
    bool limited, unreadable, truncated;
} RomScan;

static bool candidate_size(uint64_t size) {
    return size == 32768 || size == 65536 || size == 131072 || size == 262144
        || size == 524288 || size == 1048576;
}

/* Check the opened handle. A directory entry may be replaced during a scan. */
static SDL_EnumerationResult SDLCALL scan_file(void *context, const char *directory, const char *name) {
    RomScan *scan = context;
    if (++scan->entries > DIRECTORY_LIMIT) {
        scan->limited = true;
        return SDL_ENUM_FAILURE;
    }
    char path[8192];
    int n = snprintf(path, sizeof(path), "%s%s", directory, name);
    if (n <= 0 || (size_t)n >= sizeof(path)) {
        scan->unreadable = true;
        return SDL_ENUM_CONTINUE;
    }
#ifdef _WIN32
    wchar_t wide[8192];
    for (char *p = path; *p; ++p) if (*p == '/') *p = '\\';
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 8192)) {
        scan->unreadable = true;
        return SDL_ENUM_CONTINUE;
    }
    HANDLE file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (file == INVALID_HANDLE_VALUE) { scan->unreadable = true; return SDL_ENUM_CONTINUE; }
    if (!GetFileInformationByHandle(file, &info) || GetFileType(file) != FILE_TYPE_DISK
        || (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        CloseHandle(file);
        return SDL_ENUM_CONTINUE;
    }
    uint64_t size = ((uint64_t)info.nFileSizeHigh << 32) | info.nFileSizeLow;
#else
    struct stat info;
    if (lstat(path, &info) || !S_ISREG(info.st_mode)) return SDL_ENUM_CONTINUE;
    int file = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (file < 0) { scan->unreadable = true; return SDL_ENUM_CONTINUE; }
    if (fstat(file, &info) || !S_ISREG(info.st_mode)) { close(file); return SDL_ENUM_CONTINUE; }
    uint64_t size = (uint64_t)info.st_size;
#endif
    if (!candidate_size(size)) {
        if (size < 32768) scan->truncated = true;
    } else if (scan->count == ROM_LIMIT || size > ROM_BYTES-scan->bytes) {
        scan->limited = true;
    } else {
        scan->bytes += (unsigned)size;
        uint8_t *bytes = malloc((size_t)size);
#ifdef _WIN32
        DWORD received = 0;
        bool ok = bytes && ReadFile(file, bytes, (DWORD)size, &received, NULL) && received == size;
#else
        bool ok = bytes && read(file, bytes, (size_t)size) == (ssize_t)size;
#endif
        if (ok) {
            bool legacy = !SDL_strcasecmp(name,"MT32_CONTROL.ROM") || !SDL_strcasecmp(name,"CM32L_CONTROL.ROM");
            scan->files[scan->count++] = (RomImage){bytes, (size_t)size, legacy};
        } else {
            scan->unreadable = true;
            free(bytes);
        }
    }
#ifdef _WIN32
    CloseHandle(file);
#else
    close(file);
#endif
    return scan->limited ? SDL_ENUM_FAILURE : SDL_ENUM_CONTINUE;
}

typedef struct { RomImage *full, *first, *second; } RomParts;

static bool ready(const RomParts *part, bool merge) {
    return part->full || (merge && part->first && part->second);
}

static bool install_rom(RolandMusic *music, RomParts part, int expected, RomImage *owned) {
    if (part.full) {
        *owned = *part.full;
        part.full->data = NULL;
        return music->api.add_rom_data(music->synth, owned->data, owned->size, NULL) == expected;
    }
    return music->api.merge_and_add_rom_data(music->synth, part.first->data, part.first->size, NULL,
                                             part.second->data, part.second->size, NULL) == expected;
}

static bool select_roms(RolandMusic *music, RomScan *scan, bool cm32l, char *error, size_t size) {
    const char *machines[MAX_MACHINES], *choice = NULL;
    size_t count = music->api.get_machine_ids(NULL, 0);
    if (!count || count > MAX_MACHINES || music->api.get_machine_ids(machines, count) != count) {
        snprintf(error, size, "Invalid Munt machine list");
        return false;
    }
    RomParts control = {0}, pcm = {0};
    unsigned available = 0;
    bool merge = music->api.merge_and_add_rom_data != NULL;
    bool have_control = false, have_pcm = false, partial = false;
    const char *prefix = cm32l ? "cm32l_" : "mt32_";
    for (size_t m = 0; m < count; ++m) {
        const char *id = machines[m];
        if (!id || strncmp(id, prefix, strlen(prefix))) continue;
        RomParts c = {0}, p = {0};
        for (unsigned i = 0; i < scan->count; ++i) {
            RomImage *image = &scan->files[i];
            MuntRomInfo info = {0};
            if (music->api.identify_rom_data(&info, image->data, image->size, id) != 0) continue;
            if (info.control_id) {
                if (image->size == 32768) {
                    const char *half = strrchr(info.control_id, '_');
                    if (half && !strcmp(half, "_a")) c.first = image;
                    if (half && !strcmp(half, "_b")) c.second = image;
                } else if (!c.full || image->legacy) c.full = image;
            } else if (info.pcm_id) {
                const char *half = strrchr(info.pcm_id, '_');
                if (half && !strcmp(half, "_l")) p.first = image;
                else if (half && !strcmp(half, "_h")) p.second = image;
                else p.full = image;
            }
        }
        partial |= c.first || c.second || p.first || p.second;
        have_control |= ready(&c, merge);
        have_pcm |= ready(&p, merge);
        if (!ready(&c, merge) || !ready(&p, merge)) continue;
        ++available;
        bool legacy = c.full && c.full->legacy;
        bool prior = control.full && control.full->legacy;
        if (!choice || (legacy && !prior) || (legacy == prior && strcmp(id, choice) < 0)) {
            choice = id;
            control = c;
            pcm = p;
        }
    }
    if (!choice) {
        const char *missing = partial && !merge ? "Munt lacks split support"
            : !have_control && !have_pcm ? "need control and PCM"
            : !have_control ? "need matching control" : "need matching PCM";
        snprintf(error, size, "No compatible %s pair. %s%s%s", cm32l ? "CM-32L" : "MT-32", missing,
                 scan->truncated ? ". Found truncated size" : "", scan->unreadable ? ". Check read access" : "");
        return false;
    }
    music->synth = music->api.create_context((MuntReport){.v0=&reports}, NULL);
    if (!music->synth || !install_rom(music, control, 1, &music->control)
        || !install_rom(music, pcm, 2, &music->pcm)) {
        snprintf(error, size, "Munt rejected the identified control or PCM pair");
        return false;
    }
    snprintf(music->description, sizeof(music->description), "%s CONTROL %s PCM %s (%u SETS)",
             choice, control.full ? "FULL" : "SPLIT", pcm.full ? "FULL" : "SPLIT", available);
    return true;
}

const char *roland_description(const RolandMusic *music) { return music->description; }

static void short_message(RolandMusic *music, uint8_t status, uint8_t first, uint8_t second) {
    music->api.play_msg_now(music->synth, status | (uint32_t)first << 8 | (uint32_t)second << 16);
}

static void dt1(RolandMusic *music, uint8_t a, uint8_t b, uint8_t c, const uint8_t *data, size_t size) {
    uint8_t bytes[19] = {0xf0,0x41,0x10,0x16,0x12,a,b,c};
    unsigned checksum = a+b+c;
    for (size_t i = 0; i < size; ++i) {
        checksum += data[i];
        bytes[8+i] = data[i];
    }
    bytes[8+size] = (uint8_t)(-checksum & 127);
    bytes[9+size] = 0xf7;
    music->api.play_sysex_now(music->synth, bytes, (uint32_t)(10+size));
}

static void initialize(RolandMusic *music, const OriginalTables *original) {
    /* A32MT32.DLL operation 102, captured at the driver's MIDI output. */
    const OriginalRolandMessage *setup = original->roland_setup;
    for (size_t i = 0; i < sizeof(original->roland_setup)/sizeof(*setup); ++i) {
        const uint8_t *address = setup[i].address;
        dt1(music, address[0], address[1], address[2], setup[i].data, setup[i].length);
    }
    for (size_t i = 0; i < sizeof(original->roland_controls)/sizeof(original->roland_controls[0]); ++i)
        for (uint8_t channel = 1; channel <= 9; ++channel)
            short_message(music, 0xb0 | channel, original->roland_controls[i][0], original->roland_controls[i][1]);
    for (uint8_t channel = 1; channel <= 9; ++channel) {
        short_message(music, 0xe0 | channel, 0, 64);
        if (channel <= sizeof(original->roland_programs))
            short_message(music, 0xc0 | channel, original->roland_programs[channel-1], 0);
    }
}

RolandMusic *roland_create(const OriginalTables *original, bool cm32l, const char *rom_dir, const char *library, unsigned rate,
                           char *error, size_t error_size) {
    if (!rom_dir || !*rom_dir) {
        snprintf(error, error_size, "Set --roland-rom-dir to the directory containing your ROM pair");
        return NULL;
    }
    RolandMusic *music = calloc(1, sizeof(*music));
    if (!music) {
        snprintf(error, error_size, "Cannot allocate the Roland playback context");
        return NULL;
    }
    RomScan scan = {0};
    bool scanned = SDL_EnumerateDirectory(rom_dir, scan_file, &scan);
    bool selected = false;
    if (scan.limited) {
        snprintf(error, error_size, "Scan limit. Use a smaller folder (512 entries, 128 candidates, 16 MiB)");
    } else if (!scanned || !scan.count) {
        snprintf(error, error_size, "Cannot open usable ROMs. Check directory, read access and truncated sizes");
    } else {
        music->library = open_library(library);
        if (!music->library)
            snprintf(error, error_size, "Cannot load libmt32emu. Check path, architecture and dependencies (--roland-library)");
        else if (!bind_munt(&music->api, music->library))
            snprintf(error, error_size, "Incompatible Munt. Select a 2.8.6+ version 2 C API library.");
        else selected = select_roms(music, &scan, cm32l, error, error_size);
    }
    for (unsigned i = 0; i < scan.count; ++i) free(scan.files[i].data);
    if (!selected) goto failed;
    music->api.set_stereo_output_samplerate(music->synth, rate);
    if (music->api.open_synth(music->synth) != 0
        || music->api.get_actual_stereo_output_samplerate(music->synth) != rate) {
        snprintf(error, error_size, "Munt could not open %s playback at %u Hz", cm32l ? "CM-32L" : "MT-32", rate);
        goto failed;
    }
    music->rate = rate;
    initialize(music, original);
    if (error_size) error[0] = '\0';
    return music;

failed:
    roland_destroy(music);
    return NULL;
}

void roland_destroy(RolandMusic *music) {
    if (!music) return;
    if (music->synth) music->api.free_context(music->synth);
    if (music->library) SDL_UnloadObject(music->library);
    free(music->control.data);
    free(music->pcm.data);
    free(music);
}

static void finish(void *synth) {
    RolandMusic *music = synth;
    for (uint8_t channel = 0; channel < 16; ++channel) {
        if (!(music->note_channels & (1u << channel))) continue;
        short_message(music, 0xb0 | channel, 64, 0);
        short_message(music, 0xb0 | channel, 123, 0);
    }
    music->note_channels = 0;
}

bool roland_start(RolandMusic *music, XmidiSequence sequence) {
    finish(music);
    return xmidi_clock_start(&music->clock, sequence, music->rate);
}

void roland_tempo(RolandMusic *music, unsigned percent) {
    if (music) xmidi_clock_tempo(&music->clock, percent);
}

bool roland_active(const RolandMusic *music) {
    return music && xmidi_clock_active(&music->clock);
}

static void send_sysex(RolandMusic *music, XmidiEvent event) {
    uint8_t packet[MAX_SYSEX];
    size_t prefix = event.status == 0xf0;
    size_t size = prefix + event.payload_size;
    if (size < 3 || size > sizeof(packet)) return;
    packet[0] = 0xf0;
    memcpy(packet+prefix, event.payload, event.payload_size);
    if (packet[0] != 0xf0 || packet[size-1] != 0xf7) return;
    for (size_t i = 1; i < size-1; ++i)
        if (packet[i] >= 128) return;
    music->api.play_sysex_now(music->synth, packet, (uint32_t)size);
}

static void dispatch(void *synth, XmidiEvent event) {
    RolandMusic *music = synth;
    if (event.status >= 0xf0) {
        if (event.status == 0xf0 || event.status == 0xf7) send_sysex(music, event);
        return;
    }
    unsigned kind = event.status & 0xf0;
    if (kind == 0xb0 && event.first >= 110 && event.first <= 119) return;
    if (kind == 0x90 && event.second) music->note_channels |= (uint16_t)(1u << (event.status & 15));
    short_message(music, event.status, event.first, event.second);
}

static void render_pcm(void *synth, int16_t *pcm, size_t frames) {
    RolandMusic *music = synth;
    int16_t stereo[2*XMIDI_PCM_CHUNK];
    music->api.render_bit16s(music->synth, stereo, (uint32_t)frames);
    for (size_t i = 0; i < frames; ++i) pcm[i] = (int16_t)(((int)stereo[2*i]+stereo[2*i+1])/2);
}

size_t roland_render(RolandMusic *music, int16_t *pcm, size_t frames) {
    static const XmidiOutput output = {dispatch, finish, render_pcm};
    return music ? xmidi_clock_render(&music->clock, &output, music, pcm, frames) : 0;
}
