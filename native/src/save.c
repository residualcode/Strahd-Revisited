#ifndef _WIN32
#define _XOPEN_SOURCE 700
#endif
#include "save.h"
#include "profile.h"
#include "setup.h"

#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#if FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native save files require binary64 precision
#endif

enum {
    SAVE_FORMAT = 1, SAVE_FORMAT_CURSOR = 2, SAVE_FORMAT_ROSTER = 3, SAVE_FORMAT_CONDITIONS = 4, SAVE_FORMAT_HASTE = 5,
    SAVE_FORMAT_WARDS = 6, SAVE_FORMAT_DIVINE = 7,
    SAVE_FORMAT_NOTES = 8, SAVE_FORMAT_COMBINED = 9, SAVE_FORMAT_HANDS = 10,
    SAVE_FORMAT_SENSES = 11, SAVE_FORMAT_CONTAINERS = 12, SAVE_FORMAT_STORAGE = 13, SAVE_FORMAT_MAP_PINS = 14, SAVE_FORMAT_WILDLIFE = 15, SAVE_FORMAT_TAVERN = 16,
    SAVE_FORMAT_POTIONS = 17, SAVE_FORMAT_WANDS = 18, SAVE_FORMAT_DRAIN = 19, SAVE_FORMAT_WARD = 20, SAVE_FORMAT_THAC0 = 21, SAVE_BARD_V1 = 0x42440101, SAVE_DRUID_V1 = 0x44520101,
    HEADER_SIZE = 24, MAX_PAYLOAD = 1024*1024,
    MAX_AREAS = 256, MAX_ACTORS = 8192, MAX_DOORS = 4096, MAX_CHANGES = 4096
};
static const uint8_t signature[8] = {'S','T','R','A','H','D','S','V'};
static const uint64_t fraction_mask = UINT64_C(0xfffffffffffff);

typedef struct {
    uint8_t *bytes;
    size_t size, offset;
    unsigned version;
    bool reading, failed, standalone;
} SaveCodec;

const char *save_message(SaveResult result) {
    static const char *const messages[] = {
        "OK", "EMPTY SLOT", "SLOT ALREADY OCCUPIED", "SAVE DIRECTORY UNAVAILABLE OR INSIDE ORIGINAL DATA",
        "SAVE FILE COULD NOT BE READ OR WRITTEN", "SAVE IS DAMAGED OR INCOMPLETE", "SAVE VERSION IS UNSUPPORTED",
        "SAVE REQUIRES DIFFERENT ORIGINAL GAME DATA", "INVALID ADVENTURE STATE", "NOT ENOUGH MEMORY",
        "USE ENHANCED AND IMPROVED MULTICLASS EQUIPMENT", "EXPERIMENTAL PARTY REQUIRES THE OLD WAYS"
    };
    return messages[result];
}

#ifdef _WIN32
static bool wide_path(const char *path, wchar_t wide[SAVE_PATH_SIZE]) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, SAVE_PATH_SIZE) != 0;
}

static bool canonical_directory(const char *path, char out[SAVE_PATH_SIZE]) {
    wchar_t wide[SAVE_PATH_SIZE], final[SAVE_PATH_SIZE];
    if (!wide_path(path, wide)) return false;
    HANDLE dir = CreateFileW(wide, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (dir == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info;
    DWORD length = GetFileInformationByHandle(dir, &info) && (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        ? GetFinalPathNameByHandleW(dir, final, SAVE_PATH_SIZE, FILE_NAME_NORMALIZED) : 0;
    CloseHandle(dir);
    if (!length || length >= SAVE_PATH_SIZE) return false;
    return WideCharToMultiByte(CP_UTF8, 0, final, -1, out, SAVE_PATH_SIZE, NULL, NULL) != 0;
}

static bool outside_original(const char *path, const char *original) {
    wchar_t wide[SAVE_PATH_SIZE], root[SAVE_PATH_SIZE];
    if (!wide_path(path, wide) || !wide_path(original, root)) return false;
    size_t length = wcslen(root);
    return _wcsnicmp(wide, root, length) != 0 || (wide[length] && wide[length] != L'\\');
}

static bool make_directory(const char *path) {
    wchar_t wide[SAVE_PATH_SIZE];
    return wide_path(path, wide) && (CreateDirectoryW(wide, NULL) || GetLastError() == ERROR_ALREADY_EXISTS);
}

static SaveResult file_status(const char *path) {
    wchar_t wide[SAVE_PATH_SIZE];
    if (!wide_path(path, wide)) return SAVE_IO;
    DWORD flags = GetFileAttributesW(wide);
    if (flags != INVALID_FILE_ATTRIBUTES)
        return flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT) ? SAVE_IO : SAVE_OCCUPIED;
    DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? SAVE_EMPTY : SAVE_IO;
}

static FILE *open_read(const char *path) {
    wchar_t wide[SAVE_PATH_SIZE];
    return wide_path(path, wide) ? _wfopen(wide, L"rb") : NULL;
}

static void remove_temp(const char *path) {
    wchar_t wide[SAVE_PATH_SIZE];
    if (wide_path(path, wide)) DeleteFileW(wide);
}

static FILE *open_temp(const char *destination, char temporary[SAVE_PATH_SIZE]) {
    wchar_t wide[SAVE_PATH_SIZE];
    for (unsigned attempt = 0; attempt < 16; ++attempt) {
        int length = snprintf(temporary, SAVE_PATH_SIZE, "%s.%lu.%llu.%u.tmp", destination,
                              (unsigned long)GetCurrentProcessId(), (unsigned long long)GetTickCount64(), attempt);
        if (length < 0 || length >= SAVE_PATH_SIZE || !wide_path(temporary, wide)) return NULL;
        HANDLE file = CreateFileW(wide, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS) continue;
            return NULL;
        }
        int fd = _open_osfhandle((intptr_t)file, _O_WRONLY | _O_BINARY);
        FILE *stream = fd < 0 ? NULL : _fdopen(fd, "wb");
        if (!stream) {
            if (fd < 0) CloseHandle(file); else _close(fd);
            remove_temp(temporary);
        }
        return stream;
    }
    return NULL;
}

static SaveResult publish(const char *temporary, const char *destination, bool overwrite) {
    wchar_t from[SAVE_PATH_SIZE], to[SAVE_PATH_SIZE];
    if (!wide_path(temporary, from) || !wide_path(destination, to)) return SAVE_IO;
    if (MoveFileExW(from, to, overwrite ? MOVEFILE_REPLACE_EXISTING : 0)) return SAVE_OK;
    return !overwrite && file_status(destination) == SAVE_OCCUPIED ? SAVE_OCCUPIED : SAVE_IO;
}
#else
static bool canonical_directory(const char *path, char out[SAVE_PATH_SIZE]) {
    char cwd[SAVE_PATH_SIZE], absolute[SAVE_PATH_SIZE];
    if (*path != '/') {
        if (!getcwd(cwd, sizeof(cwd))) return false;
        int length = snprintf(absolute, sizeof(absolute), "%s/%s", cwd, path);
        if (length < 0 || (size_t)length >= sizeof(absolute)) return false;
        path = absolute;
    }
    char *full = realpath(path, NULL);
    if (!full) return false;
    struct stat status;
    bool ok = strlen(full) < SAVE_PATH_SIZE && stat(full, &status) == 0 && S_ISDIR(status.st_mode);
    if (ok) strcpy(out, full);
    free(full);
    return ok;
}

static bool outside_original(const char *path, const char *original) {
    /* Compare directory identities so case aliases and symlinks resolve the same way. */
    if (!strcmp(original, "/")) return false;
    char ancestor[SAVE_PATH_SIZE];
    strcpy(ancestor, path);
    char *end = ancestor+1;
    for (const char *component = original+1; component; ) {
        if (!*end) return true;
        end = strchr(end, '/');
        component = strchr(component, '/');
        if (!end) {
            if (component) return true;
            break;
        }
        if (!component) { *end = '\0'; break; }
        ++end;
        ++component;
    }
    struct stat root, here;
    return !stat(original, &root) && !stat(ancestor, &here)
        && (root.st_dev != here.st_dev || root.st_ino != here.st_ino);
}

static bool make_directory(const char *path) { return mkdir(path, 0700) == 0 || errno == EEXIST; }

static SaveResult file_status(const char *path) {
    struct stat status;
    if (!lstat(path, &status)) return S_ISREG(status.st_mode) ? SAVE_OCCUPIED : SAVE_IO;
    return errno == ENOENT ? SAVE_EMPTY : SAVE_IO;
}

static FILE *open_read(const char *path) { return fopen(path, "rb"); }
static void remove_temp(const char *path) { unlink(path); }

static FILE *open_temp(const char *destination, char temporary[SAVE_PATH_SIZE]) {
    int length = snprintf(temporary, SAVE_PATH_SIZE, "%s.tmp.XXXXXX", destination);
    if (length < 0 || length >= SAVE_PATH_SIZE) return NULL;
    int fd = mkstemp(temporary);
    if (fd < 0) return NULL;
    FILE *stream = fdopen(fd, "wb");
    if (!stream) {
        close(fd);
        remove_temp(temporary);
    }
    return stream;
}

static SaveResult publish(const char *temporary, const char *destination, bool overwrite) {
    /* link() makes first publication fail if another writer filled the slot. */
    if (overwrite) return rename(temporary, destination) == 0 ? SAVE_OK : SAVE_IO;
    if (link(temporary, destination) == 0) return SAVE_OK;
    return errno == EEXIST ? SAVE_OCCUPIED : SAVE_IO;
}
#endif

static bool directory_child(const char *directory, const char *name, char path[SAVE_PATH_SIZE]) {
#ifdef _WIN32
    /* GetFinalPathNameByHandleW returns a device path without slash normalization. */
    const char *separator = "\\";
#else
    const char *separator = "/";
#endif
    size_t size = strlen(directory);
    int length = snprintf(path, SAVE_PATH_SIZE, "%s%s%s", directory,
                          size && directory[size-1] == *separator ? "" : separator, name);
    return length > 0 && length < SAVE_PATH_SIZE;
}

static bool safe_directory(const char *path);

bool developer_path(char path[SAVE_PATH_SIZE], bool child) {
    size_t len = strlen(path);
    const char *suffix = child ? "/Developer" : "-Developer";
    if (!len || len + strlen(suffix) >= SAVE_PATH_SIZE) return false;
    strcat(path, suffix);
#ifdef _WIN32
    for (char *p = path; *p; ++p) if (*p == '/') *p = '\\';
#endif
    return safe_directory(path);
}

static bool safe_directory(const char *path) {
#ifdef _WIN32
    wchar_t wide[SAVE_PATH_SIZE];
    if (!wide_path(path, wide)) return false;
    DWORD flags = GetFileAttributesW(wide);
    return flags == INVALID_FILE_ATTRIBUTES ? GetLastError() == ERROR_FILE_NOT_FOUND
        : (flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
#else
    struct stat status;
    return lstat(path, &status) ? errno == ENOENT : S_ISDIR(status.st_mode);
#endif
}

SaveResult save_directory(const char *path, const char *original, bool create,
                          char resolved[SAVE_PATH_SIZE]) {
    char source[SAVE_PATH_SIZE];
    if (!path || !*path || strlen(path) >= SAVE_PATH_SIZE || !canonical_directory(original, source))
        return SAVE_DIRECTORY;
    if (canonical_directory(path, resolved))
        return outside_original(resolved, source) ? SAVE_OK : SAVE_DIRECTORY;

    char name[SAVE_PATH_SIZE], parent[SAVE_PATH_SIZE], candidate[SAVE_PATH_SIZE];
    strcpy(name, path);
    size_t name_length = strlen(name);
    while (name_length > 1 && (name[name_length-1] == '/'
#ifdef _WIN32
                              || name[name_length-1] == '\\'
#endif
                             )) name[--name_length] = '\0';
    /* Keep a drive root in the Windows parent path. */
    char *split = strrchr(name, '/');
#ifdef _WIN32
    char *back = strrchr(name, '\\');
    if (back && (!split || back > split)) split = back;
#endif
    const char *leaf = split ? split+1 : name;
    if (!*leaf || !strcmp(leaf, ".") || !strcmp(leaf, "..")) return SAVE_DIRECTORY;
    char base[SAVE_PATH_SIZE] = ".";
    if (split) {
        size_t length = (size_t)(split-name)+1;
        memcpy(base, name, length);
        base[length] = '\0';
    }
    if (!canonical_directory(base, parent) || !outside_original(parent, source)) return SAVE_DIRECTORY;
    if (!directory_child(parent, leaf, candidate)) return SAVE_DIRECTORY;
    if (file_status(candidate) != SAVE_EMPTY) return SAVE_DIRECTORY;
    if (!create) return SAVE_EMPTY;
    if (!make_directory(candidate) || !canonical_directory(candidate, resolved)
        || !outside_original(resolved, source)) return SAVE_DIRECTORY;
    return SAVE_OK;
}

/* Use the save writer's private temporary file and atomic, no-replace
   publication on both platforms. Never write into a linked Maps directory. */
static bool save_attachment(const char *saves,const char *original,const char *stem,const char *folder,
                            const char *suffix,const void *data,size_t length,char result[96]) {
    char base[SAVE_PATH_SIZE], child[SAVE_PATH_SIZE], dir[SAVE_PATH_SIZE];
    if (!data || !length || !*stem || strlen(stem)>56 || strspn(stem,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=strlen(stem)
        || save_directory(saves,original,true,base)!=SAVE_OK || !directory_child(base,folder,child)
        || !safe_directory(child) || save_directory(child,original,true,dir)!=SAVE_OK || strcmp(child,dir)) return false;
    for (unsigned n=1; n<=9999; ++n) {
        char file[80], path[SAVE_PATH_SIZE], temp[SAVE_PATH_SIZE];
        snprintf(file,sizeof(file),"%s-%04u.%s",stem,n,suffix);
        if (!directory_child(dir,file,path)) return false;
        SaveResult status=file_status(path);
        if (status==SAVE_OCCUPIED) continue;
        if (status!=SAVE_EMPTY) return false;
        FILE *out=open_temp(path,temp);
        if (!out) return false;
        bool ok=fwrite(data,1,length,out)==length;
        if (fclose(out)!=0) ok=false;
        status=ok ? publish(temp,path,false) : SAVE_IO;
        remove_temp(temp);
        if (status==SAVE_OCCUPIED) continue;
        if (status!=SAVE_OK) return false;
        snprintf(result,96,"%s/%s",folder,file);
        return true;
    }
    return false;
}

bool save_map_image(const char *saves,const char *original,const char *stem,const void *png,
                    size_t length,char result[96]) {
    return save_attachment(saves,original,stem,"Maps","png",png,length,result);
}

bool save_frame_trace(const char *saves,const char *original,const char *text,size_t length,char result[96]) {
    return save_attachment(saves,original,"FRAMES","Diagnostics","csv",text,length,result);
}

bool save_combat_export(const char *saves,const char *original,const char *text,size_t length,char result[96]) {
    return save_attachment(saves,original,"COMBAT","Diagnostics","txt",text,length,result);
}

static bool profile_path(const char *settings, const char *original, bool create, char path[SAVE_PATH_SIZE]) {
    char directory[SAVE_PATH_SIZE];
    if (save_directory(settings, original, create, directory) != SAVE_OK) return false;
    return directory_child(directory, "experience-profile", path);
}

const char *profile_name(ExperienceProfile profile) {
    return profile == PROFILE_CLASSIC ? "Classic" : "Enhanced";
}

/* The optional final line is fixed-width. Old files end immediately. */
static bool read_audio_defaults(FILE *file, AudioDefaults *out, GraphicsSettings *graphics, bool *party_identify, bool *plane,
                                bool *archery, bool *weapons, bool *pursuit, bool *ascending, bool *multiclass, bool *saves, bool *companions, bool *thief, WarriorMode *warrior, bool *equipment, bool *locks) {
    *saves=*companions=*thief=*warrior=*equipment=*locks=false;
    *multiclass=false;
    *ascending=false;
    *archery=*weapons=*pursuit=false;
    *plane=false;
    *party_identify=false;
    char line[17];
    size_t n = fread(line, 1, sizeof(line), file);
    if (ferror(file)) return false;
    if (!n) return true;
    if (n != 17 || memcmp(line, "audio=", 6) || line[9] != ',' || line[13] != ',' || line[16] != '\n')
        return false;
    for (unsigned i = 6; i < 16; ++i)
        if (i != 9 && i != 13 && (line[i] < '0' || line[i] > (i < 14 ? '9' : '1'))) return false;
    unsigned music = (line[6]-'0')*100 + (line[7]-'0')*10 + line[8]-'0';
    unsigned effects = (line[10]-'0')*100 + (line[11]-'0')*10 + line[12]-'0';
    if (music > 100 || effects > 100) return false;
    *out = (AudioDefaults){music, effects, line[14]=='1', line[15]=='1', true};
    /* The optional gameplay line precedes graphics, leaving old records
       byte-identical with the original caster-only scope. */
    int lead=fgetc(file);
    if (lead=='i') {
        char scope[16];
        if (!fgets(scope,sizeof scope,file) || strcmp(scope,"dentify=party\n")) return false;
        *party_identify=true;
        lead=fgetc(file);
    }
    if (lead=='p') {
        char mode[18];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"lane=improved\n")) return false;
        *plane=true;
        lead=fgetc(file);
    }
    if (lead=='a') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"rchery=improved\n")) return false;
        *archery=true;
        lead=fgetc(file);
    }
    if (lead=='w') {
        /* Both optional records begin with w. Leave warrior in its
           canonical later position even when weapons is omitted. */
        int second=fgetc(file);
        if (second=='e') {
            char mode[24];
            if (!fgets(mode,sizeof mode,file) || strcmp(mode,"apons=improved\n")) return false;
            *weapons=true;
            lead=fgetc(file);
        } else if (second!='a' || ungetc(second,file)==EOF) return false;
    }
    if (lead=='h') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"unt=improved\n")) return false;
        *pursuit=true;
        lead=fgetc(file);
    }
    if (lead=='c') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"lass=ascending\n")) return false;
        *ascending=true;
        lead=fgetc(file);
    }
    if (lead=='m') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"ulticlass=improved\n")) return false;
        *multiclass=true;
        lead=fgetc(file);
    }
    if (lead=='s') {
        /* Unknown values of this key keep Original without losing graphics. */
        static const char key[]="aves=", value[]="improved";
        for (size_t i=0;i<sizeof key-1;i++) if (fgetc(file)!=key[i]) return false;
        size_t used=0;
        bool match=true;
        int ch;
        while ((ch=fgetc(file))!='\n' && ch!=EOF) {
            if (used>=sizeof value-1 || ch!=value[used]) match=false;
            else ++used;
        }
        *saves=match && used==sizeof value-1 && ch=='\n';
        lead=fgetc(file);
    }
    if (lead=='r') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"eserve=improved\n")) return false;
        *companions=true;
        lead=fgetc(file);
    }
    if (lead=='t') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"hief=expanded\n")) return false;
        *thief=true;
        lead=fgetc(file);
    }
    if (lead=='w') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file)) return false;
        if (!strcmp(mode,"arrior=expanded\n")) *warrior=WARRIOR_EXPANDED;
        else if (!strcmp(mode,"arrior=revised\n")) *warrior=WARRIOR_REVISED;
        else return false;
        lead=fgetc(file);
    }
    if (lead=='e') {
        char mode[24];
        if (!fgets(mode,sizeof mode,file) || strcmp(mode,"quipment=improved\n")) return false;
        *equipment=true;
        lead=fgetc(file);
    }
    if (lead=='l') {
        char mode[32];
        if (!fgets(mode,sizeof mode,file) || strncmp(mode,"ockpicking=",11) || !strchr(mode,'\n')) return false;
        *locks=!strcmp(mode,"ockpicking=improved\n");
    } else if (lead!=EOF && ungetc(lead,file)==EOF) return false;
    /* The seventh legacy digit belonged to text. Never interpret it as
       an enabled model. The model/sky pair optionally precedes the renderer. */
    enum { LEGACY = 17, EXTENDED = 19, RENDERER = 20, OUTDOORS = 24, ROOFS = 25, AIR = 27, GOTHIC = 28, DETAIL = 29 };
    char record[12+FX_COUNT];
    n = fread(record, 1, sizeof(record), file);
    if (ferror(file)) return false;
    if (!n) return true;
    if ((n != LEGACY && n != EXTENDED && n != RENDERER && n != OUTDOORS && n != ROOFS && n != AIR && n != GOTHIC && (n < DETAIL || n > 11+FX_COUNT)) || memcmp(record,"graphics=",9) || record[n-1]!='\n'
        || (record[15]!='0' && record[15]!='1')) return false;
    for (unsigned i = 0; i < FX_COUNT; ++i) {
        if ((i >= FX_MODELS && n == LEGACY) || (i >= FX_RENDERER && n < RENDERER)
            || (i >= FX_OUTDOORS && n < OUTDOORS) || (i >= FX_ROOFS && n < ROOFS) || (i >= FX_AIR && n < AIR)
            || (i >= FX_GOTHIC && n < GOTHIC) || (i >= FX_DETAIL && n < DETAIL+i-FX_DETAIL)) {
            graphics->value[i] = 0;
            continue;
        }
        unsigned digit = (unsigned)(record[9+i+(i>=FX_MODELS)]-'0');
        /* Import the legacy GPU Forest choice as accelerated presentation
           in builds without that experimental renderer. */
        if (i == FX_RENDERER && digit == 2) digit = graphics_max(i);
        if (digit > graphics_max(i)) return false;
        graphics->value[i] = (unsigned char)digit;
    }
    return true;
}

static bool write_audio_defaults(FILE *file, AudioDefaults audio, GraphicsSettings graphics, bool party_identify, bool plane,
                                 bool archery, bool weapons, bool pursuit, bool ascending, bool multiclass, bool saves, bool companions, bool thief, WarriorMode warrior, bool equipment, bool locks) {
    bool any = false;
    for (unsigned i = 0; i < FX_COUNT; ++i) {
        if (graphics.value[i] > graphics_max(i)) return false;
        any |= graphics.value[i] != 0;
    }
    if (!audio.present) return !any && !party_identify && !plane && !archery && !weapons && !pursuit && !ascending && !multiclass && !saves && !companions && !thief && !warrior && !equipment && !locks;
    if (audio.music > 100 || audio.effects > 100 ||
        fprintf(file, "audio=%03u,%03u,%d%d\n", audio.music, audio.effects, audio.mute_music, audio.mute_effects) != 17) return false;
    if (party_identify && fputs("identify=party\n",file)<0) return false;
    if (plane && fputs("plane=improved\n",file)<0) return false;
    if (archery && fputs("archery=improved\n",file)<0) return false;
    if (weapons && fputs("weapons=improved\n",file)<0) return false;
    if (pursuit && fputs("hunt=improved\n",file)<0) return false;
    if (ascending && fputs("class=ascending\n",file)<0) return false;
    if (multiclass && fputs("multiclass=improved\n",file)<0) return false;
    if (saves && fputs("saves=improved\n",file)<0) return false;
    if (companions && fputs("reserve=improved\n",file)<0) return false;
    if (thief && fputs("thief=expanded\n",file)<0) return false;
    if (warrior>WARRIOR_REVISED) return false;
    if (warrior && fputs(warrior==WARRIOR_REVISED ? "warrior=revised\n" : "warrior=expanded\n",file)<0) return false;
    if (equipment && fputs("equipment=improved\n",file)<0) return false;
    if (locks && fputs("lockpicking=improved\n",file)<0) return false;
    if (!any) return true;
    if (fputs("graphics=", file) < 0) return false;
    for (unsigned i = 0; i < FX_MODELS; ++i)
        if (fputc('0'+graphics.value[i], file) == EOF) return false;
    if (fputc('0',file)==EOF) return false;
    bool outdoors = false;
    for (unsigned i=FX_OUTDOORS; i<FX_COUNT; ++i) outdoors |= graphics.value[i]!=0;
    if ((graphics.value[FX_MODELS] || graphics.value[FX_SKY] || graphics.value[FX_RENDERER] || outdoors)
        && fprintf(file,"%u%u",(unsigned)graphics.value[FX_MODELS],(unsigned)graphics.value[FX_SKY])!=2) return false;
    if ((graphics.value[FX_RENDERER] || outdoors) && fputc('0'+graphics.value[FX_RENDERER],file)==EOF) return false;
    unsigned count = graphics.value[FX_DETAIL] ? FX_WEAVE :
                     graphics.value[FX_GOTHIC] ? FX_DETAIL :
                     graphics.value[FX_AIR] || graphics.value[FX_LIGHTNING] ? FX_GOTHIC :
                     graphics.value[FX_ROOFS] ? FX_AIR : FX_ROOFS;
    for (unsigned i=FX_WEAVE; i<FX_COUNT; ++i)
        if (graphics.value[i]) count=i+1;
    if (outdoors)
        for (unsigned i=FX_OUTDOORS; i<count; ++i)
            if (fputc('0'+graphics.value[i],file)==EOF) return false;
    return fputc('\n',file)!=EOF;
}

ExperienceProfile defaults_read(const char *settings, const char *original, AudioDefaults *audio) {
    return preferences_read(settings, original, audio, NULL);
}

ExperienceProfile preferences_read(const char *settings, const char *original, AudioDefaults *audio,
                       GraphicsSettings *graphics) {
    SetupPreferences prefs={0};
    ExperienceProfile profile=player_preferences_read(settings,original,&prefs);
    if (audio) *audio=prefs.audio;
    if (graphics) *graphics=prefs.graphics;
    return profile;
}

ExperienceProfile player_preferences_read(const char *settings,const char *original,SetupPreferences *prefs) {
    char path[SAVE_PATH_SIZE];
    if (!profile_path(settings, original, false, path) || file_status(path) != SAVE_OCCUPIED)
        return PROFILE_ENHANCED;
    FILE *file = open_read(path);
    if (!file) return PROFILE_ENHANCED;
    char line[16];
    bool identify=false,plane=false,archery=false,weapons=false,pursuit=false,ascending=false,multiclass=false,saves=false,companions=false,thief=false,equipment=false,locks=false;
    WarriorMode warrior=WARRIOR_ORIGINAL;
    GraphicsSettings effects = {0};
    AudioDefaults value = {0};
    bool ok = fgets(line, sizeof(line), file) && (!strcmp(line, "classic\n") || !strcmp(line, "enhanced\n"))
        && read_audio_defaults(file, &value, &effects, &identify, &plane, &archery, &weapons, &pursuit, &ascending, &multiclass, &saves, &companions, &thief, &warrior, &equipment, &locks);
    if (fclose(file)) ok = false;
    if (ok) {
        prefs->audio=value;
        prefs->graphics=effects;
        prefs->party_identify=identify;
        prefs->improved_plane=plane;
        prefs->improved_archery=archery;
        prefs->improved_weapons=weapons;
        prefs->improved_pursuit=pursuit;
        prefs->ascending_ac=ascending;
        prefs->improved_multiclass=multiclass;
        prefs->improved_saves=saves;
        prefs->improved_companions=companions;
        prefs->expanded_thief=thief;
        prefs->improved_lockpicking=locks;
        prefs->expanded_warrior=warrior;
        prefs->improved_equipment=equipment;
    }
    return ok && line[0] == 'c' ? PROFILE_CLASSIC : PROFILE_ENHANCED;
}

ExperienceProfile profile_read(const char *settings, const char *original) {
    return defaults_read(settings, original, NULL);
}

bool profile_write(const char *settings, const char *original, ExperienceProfile profile) {
    return defaults_write(settings, original, profile, (AudioDefaults){0});
}

bool defaults_write(const char *settings, const char *original, ExperienceProfile profile, AudioDefaults audio) {
    return preferences_write(settings, original, profile, audio, (GraphicsSettings){0});
}

bool preferences_write(const char *settings, const char *original, ExperienceProfile profile, AudioDefaults audio,
                       GraphicsSettings graphics) {
    SetupPreferences prefs={.profile=profile,.audio=audio,.graphics=graphics};
    return player_preferences_write(settings,original,&prefs);
}

bool player_preferences_write(const char *settings,const char *original,const SetupPreferences *prefs) {
    ExperienceProfile profile=prefs->profile;
    char path[SAVE_PATH_SIZE], temporary[SAVE_PATH_SIZE];
    if (!profile_path(settings, original, true, path)) return false;
    SaveResult status = file_status(path);
    if (status != SAVE_EMPTY && status != SAVE_OCCUPIED) return false;
    FILE *file = open_temp(path, temporary);
    if (!file) return false;
    const char *value = profile == PROFILE_CLASSIC ? "classic\n" : "enhanced\n";
    bool ok = fputs(value, file) >= 0 && write_audio_defaults(file, prefs->audio, prefs->graphics, prefs->party_identify, prefs->improved_plane,
                                prefs->improved_archery, prefs->improved_weapons, prefs->improved_pursuit, prefs->ascending_ac, prefs->improved_multiclass, prefs->improved_saves, prefs->improved_companions, prefs->expanded_thief, prefs->expanded_warrior, prefs->improved_equipment, prefs->improved_lockpicking);
    if (fflush(file)) ok = false;
    if (fclose(file)) ok = false;
    if (ok) ok = publish(temporary, path, true) == SAVE_OK;
    remove_temp(temporary);
    return ok;
}


static const char setup_header[] = "MistEngine setup 1";
static const char *const setup_keys[] = {"game=", "original=", "roms=", "munt="};
static const char *const setup_music[] = {"adlib", "mt32", "cm32l"};

static bool setup_path_value(const char *value) {
    for (; *value; ++value)
        if ((unsigned char)*value < 32 || (unsigned char)*value == 127) return false;
    return true;
}

static bool setup_line(FILE *file, char *line, size_t capacity) {
    if (!fgets(line, (int)capacity, file)) return false;
    size_t size = strlen(line);
    if (!size || line[size-1] != '\n') return false;
    line[size-1] = '\0';
    return setup_path_value(line);
}

static bool setup_file(const char *directory, char path[SAVE_PATH_SIZE]) {
    return directory_child(directory, "setup-preferences", path);
}

bool setup_preferences_read(const char *settings, SetupPreferences *out) {
    char directory[SAVE_PATH_SIZE], path[SAVE_PATH_SIZE];
    if (!settings || !*settings || !canonical_directory(settings, directory)
        || !setup_file(directory, path) || file_status(path) != SAVE_OCCUPIED) return false;
    FILE *file = open_read(path);
    if (!file) return false;
    SetupPreferences value = {0};
    char line[SAVE_PATH_SIZE+16];
    bool ok = setup_line(file, line, sizeof(line)) && !strcmp(line, setup_header);
    for (unsigned i = 0; ok && i < SETUP_PATHS; ++i) {
        size_t prefix = strlen(setup_keys[i]);
        ok = setup_line(file, line, sizeof(line)) && !strncmp(line, setup_keys[i], prefix)
            && strlen(line+prefix) < sizeof(value.paths[i]);
        if (ok) strcpy(value.paths[i], line+prefix);
    }
    ok = ok && setup_line(file, line, sizeof(line));
    if (ok && !strcmp(line, "profile=classic")) value.profile = PROFILE_CLASSIC;
    else if (ok && strcmp(line, "profile=enhanced")) ok = false;
    ok = ok && setup_line(file, line, sizeof(line)) && !strncmp(line, "music=", 6);
    if (ok) {
        unsigned backend = 0;
        while (backend < sizeof(setup_music)/sizeof(*setup_music) && strcmp(line+6, setup_music[backend]))
            ++backend;
        ok = backend < sizeof(setup_music)/sizeof(*setup_music);
        if (ok) value.backend = (MusicBackend)backend;
    }
    ok = ok && *value.paths[SETUP_GAME] && read_audio_defaults(file, &value.audio, &value.graphics, &value.party_identify, &value.improved_plane,
                                &value.improved_archery, &value.improved_weapons, &value.improved_pursuit, &value.ascending_ac, &value.improved_multiclass, &value.improved_saves, &value.improved_companions, &value.expanded_thief, &value.expanded_warrior, &value.improved_equipment, &value.improved_lockpicking);
    if (fclose(file)) ok = false;
    if (ok) *out = value;
    return ok;
}

bool setup_preferences_write(const char *settings, const SetupPreferences *prefs) {
    if (!*prefs->paths[SETUP_GAME] || (unsigned)prefs->backend >= sizeof(setup_music)/sizeof(*setup_music)
        || (prefs->profile != PROFILE_CLASSIC && prefs->profile != PROFILE_ENHANCED)) return false;
    for (unsigned i = 0; i < SETUP_PATHS; ++i)
        if (!setup_path_value(prefs->paths[i])) return false;
    char directory[SAVE_PATH_SIZE], path[SAVE_PATH_SIZE], temporary[SAVE_PATH_SIZE];
    const char *original = prefs->paths[SETUP_ORIGINAL];
    if (*original) {
        SaveResult result = save_directory(settings, original, false, directory);
        if (result != SAVE_OK && result != SAVE_EMPTY) return false;
    }
    if (save_directory(settings, prefs->paths[SETUP_GAME], true, directory) != SAVE_OK
        || !setup_file(directory, path)) return false;
    SaveResult status = file_status(path);
    if (status != SAVE_EMPTY && status != SAVE_OCCUPIED) return false;
    FILE *file = open_temp(path, temporary);
    if (!file) return false;
    bool ok = fprintf(file, "%s\n", setup_header) >= 0;
    for (unsigned i = 0; ok && i < SETUP_PATHS; ++i)
        ok = fprintf(file, "%s%s\n", setup_keys[i], prefs->paths[i]) >= 0;
    if (ok)
        ok = fprintf(file, "profile=%s\nmusic=%s\n",
                     prefs->profile == PROFILE_CLASSIC ? "classic" : "enhanced",
                     setup_music[prefs->backend]) >= 0 && write_audio_defaults(file, prefs->audio, prefs->graphics, prefs->party_identify, prefs->improved_plane,
                                prefs->improved_archery, prefs->improved_weapons, prefs->improved_pursuit, prefs->ascending_ac, prefs->improved_multiclass, prefs->improved_saves, prefs->improved_companions, prefs->expanded_thief, prefs->expanded_warrior, prefs->improved_equipment, prefs->improved_lockpicking);
    if (fflush(file)) ok = false;
    if (fclose(file)) ok = false;
    if (ok) ok = publish(temporary, path, true) == SAVE_OK;
    remove_temp(temporary);
    return ok;
}

static bool slot_path(const char *directory, unsigned slot, char path[SAVE_PATH_SIZE]) {
    if (slot >= SAVE_SLOTS) return false;
    int n = snprintf(path, SAVE_PATH_SIZE, "%s/slot-%u.strahd", directory, slot+1);
#ifdef _WIN32
    if (n > 0 && n < SAVE_PATH_SIZE)
        for (char *p = path; *p; ++p) if (*p == '/') *p = '\\';
#endif
    return n > 0 && n < SAVE_PATH_SIZE;
}

static uint32_t crc32(uint32_t crc, const uint8_t *bytes, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return crc;
}

static uint32_t game_fingerprint(const GameData *game) {
    uint32_t crc = UINT32_MAX;
    const GdArchive *const archives[] = {&game->levels, &game->npc_definitions, &game->object_definitions};
    for (unsigned i = 0; i < sizeof(archives)/sizeof(*archives); ++i)
        crc = crc32(crc, archives[i]->bytes, archives[i]->size);
    return crc ^ UINT32_MAX;
}

static uint64_t little_endian(uint8_t *bytes, unsigned width, uint64_t value, bool reading) {
    if (reading) value = 0;
    for (unsigned i = 0; i < width; ++i) {
        if (reading) value |= (uint64_t)bytes[i] << (8*i);
        else bytes[i] = (uint8_t)(value >> (8*i));
    }
    return value;
}

static uint8_t *reserve(SaveCodec *codec, size_t count) {
    if (codec->failed || count > codec->size-codec->offset) {
        codec->failed = true;
        return NULL;
    }
    uint8_t *bytes = codec->bytes+codec->offset;
    codec->offset += count;
    return bytes;
}

static uint64_t number(SaveCodec *codec, unsigned width, uint64_t value) {
    uint8_t *bytes = reserve(codec, width);
    return bytes ? little_endian(bytes, width, value, codec->reading) : 0;
}

/* Numeric conversion defines the binary64 wire bits without relying on host memory layout. */
static uint64_t real_bits(double value) {
    if (!isfinite(value)) return UINT64_C(0x7ff0000000000000);
    uint64_t sign = signbit(value) ? UINT64_C(1) << 63 : 0;
    value = fabs(value);
    if (value < DBL_MIN) return sign | (uint64_t)ldexp(value, 1074);
    int exponent;
    double significand = frexp(value, &exponent);
    return sign | (uint64_t)(exponent+1022) << 52 | ((uint64_t)ldexp(significand, 53) & fraction_mask);
}

static double bits_real(uint64_t bits) {
    unsigned exponent = (unsigned)((bits >> 52) & 2047);
    uint64_t fraction = bits & fraction_mask;
    if (exponent == 2047) return NAN;
    double value = exponent ? ldexp((double)((UINT64_C(1) << 52) | fraction), (int)exponent-1075)
                            : ldexp((double)fraction, -1074);
    return bits >> 63 ? -value : value;
}

static void transfer(SaveCodec *codec, void *target, size_t length) {
    uint8_t *bytes = reserve(codec, length);
    if (bytes) {
        if (codec->reading) memcpy(target, bytes, length);
        else memcpy(bytes, target, length);
    }
}

#define UNSIGNED(field, width) do { \
    if (codec->reading) (field) = number(codec, width, 0); \
    else number(codec, width, (field)); \
} while (0)
#define FLAG(field) do { \
    if (codec->reading) { \
        uint64_t flag = number(codec, 1, 0); \
        (field) = flag != 0; \
        if (flag > 1) codec->failed = true; \
    } else number(codec, 1, (field)); \
} while (0)
#define SIGNED(field) do { \
    if (codec->reading) { \
        int raw = (int)number(codec, 2, 0); \
        (field) = raw < 32768 ? raw : raw-65536; \
    } else if ((field) < INT16_MIN || (field) > INT16_MAX) codec->failed = true; \
    else number(codec, 2, (uint16_t)(field)); \
} while (0)
#define REAL(field) do { \
    if (codec->reading) (field) = bits_real(number(codec, 8, 0)); \
    else number(codec, 8, real_bits(field)); \
} while (0)
#define ARRAY(field) transfer(codec, field, sizeof(field))

/* Counts have both per-array and total caps before allocation or iteration. */
static void *read_array(SaveCodec *codec, size_t count, size_t limit, size_t element) {
    if (count > limit) codec->failed = true;
    if (!count || codec->failed) return NULL;
    void *array = calloc(count, element);
    if (!array) codec->failed = true;
    return array;
}

/* The standalone trials used v8 and v9 without the campaign's notes
   section. Their party fields match the combined v10 and v11 layouts. */
static bool shared_version(unsigned version) {
    return version==SAVE_FORMAT_NOTES || version==SAVE_FORMAT_COMBINED;
}

static unsigned combat_format(const SaveCodec *codec) {
    if (codec->standalone)
        return codec->version==SAVE_FORMAT_NOTES ? SAVE_FORMAT_HANDS : SAVE_FORMAT_SENSES;
    return codec->version==SAVE_FORMAT_NOTES ? SAVE_FORMAT_CONDITIONS : codec->version;
}

static void member_fields(SaveCodec *codec, CampaignMember *member) {
    if (codec->version==SAVE_DRUID_V1) {
        UNSIGNED(member->form,1);
        UNSIGNED(member->spent_forms,1);
    }
    if (codec->version==SAVE_BARD_V1 || codec->version==SAVE_DRUID_V1) {
        UNSIGNED(member->verse_until,8);
        UNSIGNED(member->verse_ready,8);
    }
    ARRAY(member->name);
    SIGNED(member->hp); SIGNED(member->max_hp); SIGNED(member->portrait_offset);
    ARRAY(member->attributes); ARRAY(member->base_attributes);
    ARRAY(member->classes); ARRAY(member->levels);
    UNSIGNED(member->race, 1); UNSIGNED(member->sex, 1); UNSIGNED(member->alignment, 1);
    UNSIGNED(member->age, 2);
    UNSIGNED(member->exceptional_strength, 1); UNSIGNED(member->base_exceptional_strength, 1);
    for (unsigned i = 0; i < PARTY_CLASSES; ++i) UNSIGNED(member->experience[i], 4);
    for (unsigned i = 0; i < PARTY_HANDS; ++i) UNSIGNED(member->hand_ready[i], 8);
    ARRAY(member->spellbook);
    if (codec->version >= SAVE_FORMAT_CONDITIONS) {
        UNSIGNED(member->conditions, 2);
        UNSIGNED(member->slow_poison_until, 8);
        FLAG(member->negative_plane);
        FLAG(member->drained_fatal);
    }
    if (combat_format(codec) >= SAVE_FORMAT_HASTE) UNSIGNED(member->haste_until, 8);
    if (combat_format(codec) >= SAVE_FORMAT_WARDS) {
        UNSIGNED(member->shield_until, 8); UNSIGNED(member->scales_until, 8);
        UNSIGNED(member->stoneskin, 1);
    }
    if (combat_format(codec) >= SAVE_FORMAT_DIVINE) {
        DivineState *d=&member->divine;
        UNSIGNED(d->bless_until,8); UNSIGNED(d->aid_until,8);
        UNSIGNED(d->prayer_until,8); UNSIGNED(d->hidden_until,8);
        UNSIGNED(d->aid_hp,4); FLAG(d->fortified);
    }
    if (combat_format(codec)>=SAVE_FORMAT_HANDS) {
        for (unsigned h=0;h<PARTY_HANDS;++h) UNSIGNED(member->magic_until[h],8);
        for (unsigned i=0;i<2;++i) {
            UNSIGNED(member->draw_until[i],8);
            UNSIGNED(member->draw_bonus[i],1);
        }
        UNSIGNED(member->drain_until,8);
        UNSIGNED(member->drain_hp,1);
    }
    if (combat_format(codec)>=SAVE_FORMAT_SENSES) {
        unsigned senses=combat_format(codec)>=SAVE_FORMAT_WANDS ? SENSE_COUNT : SENSE_ENEMIES;
        for (unsigned i=0;i<senses;++i) UNSIGNED(member->sense_until[i],8);
        FLAG(member->invisible);
    }
    if (combat_format(codec)>=SAVE_FORMAT_POTIONS) {
        UNSIGNED(member->fire_until,8);
        UNSIGNED(member->giant_until,8);
        UNSIGNED(member->speed_until,8);
        UNSIGNED(member->giant_bonus,1);
    }
    if (combat_format(codec)>=SAVE_FORMAT_DRAIN) {
        UNSIGNED(member->strength_loss,1);
        UNSIGNED(member->strength_recovery,8);
    }
    if (combat_format(codec)>=SAVE_FORMAT_WARD) {
        UNSIGNED(member->plane_until,8);
        FLAG(member->plane_spent);
    }
    if (combat_format(codec)>=SAVE_FORMAT_THAC0) {
        UNSIGNED(member->retained_thac0,1);
        if (member->retained_thac0>21) codec->failed=true;
    } else if (codec->reading) member->retained_thac0=0;
    UNSIGNED(member->spell_armor, 2); UNSIGNED(member->blur_until, 8);
    SIGNED(member->base_armor_class); UNSIGNED(member->identified, 4);
    for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i) {
        int item = member->inventory[i];
        SIGNED(item);
        if (codec->reading) member->inventory[i] = (int16_t)item;
    }
}

static void campaign_fields(SaveCodec *codec, Campaign *campaign) {
    if (codec->reading) campaign->active = true;
    if (codec->version>=SAVE_FORMAT_WARD) FLAG(campaign->strahd_wrath_awakened);
    FLAG(campaign->arrived); UNSIGNED(campaign->random, 4);
    ARRAY(campaign->original_flags); SIGNED(campaign->assassin_hp);
    UNSIGNED(campaign->combat_tick, 8); UNSIGNED(campaign->spell_ready, 8);
    REAL(campaign->combat_remainder); UNSIGNED(campaign->next_hand, 1);
    unsigned members = codec->version >= SAVE_FORMAT_ROSTER ? campaign_size(campaign) : SAVE_LEGACY_MEMBERS;
    if (campaign->next_hand >= members*PARTY_HANDS) codec->failed = true;
    REAL(campaign->hour_elapsed); FLAG(campaign->camp_contents_available);
    for (unsigned i = 0; i < CAMP_CONTAINERS; ++i) {
        for (unsigned j = 0; j < CAMP_CONTAINER_SLOTS; ++j) {
            int item = campaign->camp_contents[i][j];
            SIGNED(item);
            if (codec->reading) campaign->camp_contents[i][j] = (int16_t)item;
        }
    }
}

static void actor_fields(SaveCodec *codec, NpcActor *actor) {
    UNSIGNED(actor->record_offset, 4); UNSIGNED(actor->x_fixed, 4); UNSIGNED(actor->y_fixed, 4);
    UNSIGNED(actor->heading, 1); UNSIGNED(actor->gait, 1); UNSIGNED(actor->wait, 2);
    SIGNED(actor->hp); FLAG(actor->awake); FLAG(actor->alternate_hit);
    if (combat_format(codec) >= SAVE_FORMAT_WARDS) { FLAG(actor->slowed); FLAG(actor->held); }
    if (combat_format(codec) >= SAVE_FORMAT_DIVINE) FLAG(actor->turned);
    UNSIGNED(actor->phase, 1); UNSIGNED(actor->disposition, 1);
}

static void clock_fields(SaveCodec *codec, AnimationClock *clock) {
    UNSIGNED(clock->ticks, 8); REAL(clock->remainder);
}

/* Versions 1 and 2 have an implicit founding pair and no companion
   records. Decode into a zero-initialized adventure, so those files
   promote without creating characters, items or new flags. Version 3
   adds an explicit count, four one-based template IDs and a bit set of
   dismissed templates before the member records. All records retain
   the existing field layout. The mask imposes a unique, bounded order. */
static bool roster_valid(const Campaign *campaign, unsigned count) {
    unsigned used = campaign->departed_mask, founders = 0;
    if (campaign->waiting_mask & ~used) return false;
    if (count < CAMPAIGN_FOUNDERS || count > PARTY_CAPACITY || used >> PARTY_TEMPLATES) return false;
    for (unsigned i = 0; i < PARTY_CAPACITY; ++i) {
        unsigned id = campaign->companion[i];
        if (i >= count) {
            if (id) return false;
        } else if (!id) {
            ++founders;
        } else {
            if (id > PARTY_TEMPLATES || (used & (1u << (id-1)))) return false;
            used |= 1u << (id-1);
        }
    }
    return founders == CAMPAIGN_FOUNDERS;
}

static void prefix_fields(SaveCodec *codec, SavedAdventure *state) {
    Campaign *campaign = &state->campaign;
    UNSIGNED(state->level, 2); UNSIGNED(campaign->hour, 1); UNSIGNED(state->member, 1);
    unsigned count = SAVE_LEGACY_MEMBERS;
    if (codec->version >= SAVE_FORMAT_ROSTER) {
        if (!codec->reading) count = campaign_size(campaign);
        UNSIGNED(count, 1);
        ARRAY(campaign->companion);
        UNSIGNED(campaign->departed_mask, 2);
        if (codec->version >= SAVE_FORMAT_TAVERN) {
            UNSIGNED(campaign->waiting_mask, 2);
            if (codec->version==SAVE_FORMAT_TAVERN && !campaign->waiting_mask) codec->failed = true;
        }
        if (codec->version == SAVE_FORMAT_ROSTER && count == CAMPAIGN_FOUNDERS && !campaign->departed_mask) codec->failed = true;
    } else if (campaign->departed_mask) codec->failed = true;
    if (codec->failed || state->member >= count || !roster_valid(campaign,count)) {
        codec->failed = true;
        return;
    }
    for (unsigned i = 0; i < count; ++i) member_fields(codec, &campaign->party[i]);
    for (unsigned id = 0; id < PARTY_TEMPLATES; ++id)
        if (campaign->departed_mask & (1u << id)) member_fields(codec, &campaign->departed[id]);
}

static void world_fields(SaveCodec *codec, WorldState *world) {
    UNSIGNED(world->count, 4);
    if (codec->reading) {
        world->doors = read_array(codec, world->count, MAX_DOORS, sizeof(*world->doors));
        world->capacity = world->count;
    } else if (world->count > MAX_DOORS) codec->failed = true;
    for (size_t i = 0; i < world->count && !codec->failed; ++i) {
        WorldDoor *door = &world->doors[i];
        UNSIGNED(door->area_id, 2); UNSIGNED(door->original_record_id, 4);
        REAL(door->fraction); FLAG(door->target_open); FLAG(door->moving);
        if (combat_format(codec)>=SAVE_FORMAT_SENSES) FLAG(door->seal_changed);
    }
    UNSIGNED(world->change_count, 4);
    if (codec->reading) {
        world->changes = read_array(codec, world->change_count, MAX_CHANGES, sizeof(*world->changes));
        world->change_capacity = world->change_count;
    } else if (world->change_count > MAX_CHANGES) codec->failed = true;
    for (size_t i = 0; i < world->change_count && !codec->failed; ++i) {
        WorldChange *change = &world->changes[i];
        UNSIGNED(change->area_id, 2); UNSIGNED(change->cell_or_record, 4);
        UNSIGNED(change->kind, 1); UNSIGNED(change->value, 2);
    }
}

static void area_fields(SaveCodec *codec, SavedAdventure *state, unsigned levels) {
    if (!levels || levels > MAX_AREAS) codec->failed = true;
    if (codec->reading) {
        state->animation = read_array(codec, levels, MAX_AREAS, sizeof(*state->animation));
        state->npcs.areas = read_array(codec, levels, MAX_AREAS, sizeof(*state->npcs.areas));
        if (state->npcs.areas) state->npcs.count = levels;
    }
    unsigned total_actors = 0;
    for (unsigned i = 0; i < levels && !codec->failed; ++i) {
        clock_fields(codec, &state->animation[i]);
        NpcArea empty = {0};
        NpcArea *area = state->npcs.areas ? &state->npcs.areas[i] : &empty;
        FLAG(area->initialized);
        if (!area->initialized) continue;
        UNSIGNED(area->entry_hour, 1); REAL(area->elapsed); UNSIGNED(area->count, 4);
        if (area->count > MAX_ACTORS-total_actors) { codec->failed = true; break; }
        total_actors += area->count;
        if (codec->reading) area->actors = read_array(codec, area->count, MAX_ACTORS, sizeof(*area->actors));
        for (unsigned j = 0; j < area->count && !codec->failed; ++j) {
            actor_fields(codec, &area->actors[j]);
            if (codec->version>=SAVE_FORMAT_WILDLIFE) UNSIGNED(area->actors[j].wildlife_tick,1);
        }
    }
}

static void adventure_fields(SaveCodec *codec, SavedAdventure *state, unsigned levels) {
    prefix_fields(codec, state);
    REAL(state->x); REAL(state->y); REAL(state->yaw); REAL(state->pitch);
    campaign_fields(codec, &state->campaign);
    actor_fields(codec, &state->opening); clock_fields(codec, &state->opening_clock);
    if (!state->campaign.arrived) {
        for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i) {
            GdPlacement *loot = &state->loot[i];
            UNSIGNED(loot->x_fixed, 4); UNSIGNED(loot->y_fixed, 4); FLAG(loot->hidden);
        }
    }
    area_fields(codec, state, levels);
    world_fields(codec, &state->world);
    UNSIGNED(state->drop_count, 4);
    if (codec->reading) state->drops = read_array(codec, state->drop_count, SAVE_MAX_DROPS, sizeof(*state->drops));
    else if (state->drop_count > SAVE_MAX_DROPS) codec->failed = true;
    for (unsigned i = 0; i < state->drop_count && !codec->failed; ++i) {
        DroppedItem *drop = &state->drops[i];
        GdPlacement *item = &drop->placement;
        FLAG(item->hidden);
        if (item->hidden) continue;
        UNSIGNED(drop->area, 2); UNSIGNED(item->type_id, 2);
        UNSIGNED(item->x_fixed, 4); UNSIGNED(item->y_fixed, 4); FLAG(item->identified);
        if (codec->reading) {
            item->kind = GD_PLACEMENT_OBJECT;
            item->record_offset = UINT32_MAX-i;
            item->in_bounds = item->player_drop = true;
        }
    }
    if (codec->version == SAVE_FORMAT_CURSOR || codec->version >= SAVE_FORMAT_ROSTER) {
        UNSIGNED(state->campaign.cursor_item, 2);
        FLAG(state->campaign.cursor_identified);
    }
    if (codec->version >= SAVE_FORMAT_CONDITIONS) {
        if (codec->version>=SAVE_FORMAT_WANDS) {
            ARRAY(state->campaign.wand_spent);
            for (unsigned i=0;i<11;++i) if (state->campaign.wand_spent[i]>12) codec->failed=true;
        }
        ARRAY(state->campaign.quiver_spent);
        if (codec->version >= SAVE_FORMAT_CONTAINERS) ARRAY(state->campaign.container_taken);
        if (codec->version >= SAVE_FORMAT_STORAGE)
            for (unsigned g=0; g<ORIGINAL_CONTAINERS; ++g)
                for (unsigned s=0; s<CAMP_CONTAINER_SLOTS; ++s) {
                    UNSIGNED(state->campaign.stored[g][s],2);
                }
        for (unsigned i=0; i<64; ++i) if (state->campaign.quiver_spent[i]>8) codec->failed=true;
        for (unsigned i=0; i<CHART_AREAS; ++i) {
            bool present=state->history.area[i]!=NULL;
            FLAG(present);
            if (!present) continue;
            if (codec->reading) state->history.area[i]=read_array(codec,CHART_BYTES,CHART_BYTES,1);
            if (codec->failed || !state->history.area[i]) { codec->failed=true; return; }
            transfer(codec,state->history.area[i],CHART_BYTES);
        }
    }
    if (codec->version>=SAVE_FORMAT_NOTES && !codec->standalone) {
        Exploration *h=&state->history;
        UNSIGNED(h->count,1);
        if ((!h->count && codec->version<SAVE_FORMAT_HANDS) || h->count>CHART_NOTES) { codec->failed=true; return; }
        for (unsigned i=0;i<h->count;++i) {
            ChartNote *n=h->notes+i;
            UNSIGNED(n->level,1);
            UNSIGNED(n->x,1);
            UNSIGNED(n->y,1);
            unsigned len=0;
            if (!codec->reading) while (len<=CHART_LABEL && n->label[len]) ++len;
            UNSIGNED(len,1);
            if (!len || len>CHART_LABEL) { codec->failed=true; return; }
            transfer(codec,n->label,len);
            if (codec->reading) n->label[len]=0;
            for (unsigned j=0;j<len;++j)
                if (n->label[j]<32 || n->label[j]>126) codec->failed=true;
        }
    }
}

void exploration_free(Exploration *history) {
    for (unsigned i=0; i<CHART_AREAS; ++i) free(history->area[i]);
    *history=(Exploration){0};
}

void save_free(SavedAdventure *state) {
    world_state_free(&state->world);
    npc_world_free(&state->npcs);
    free(state->animation);
    free(state->drops);
    exploration_free(&state->history);
    *state = (SavedAdventure){0};
}

static bool in_range(double value, double minimum, double maximum) {
    return isfinite(value) && value >= minimum && value <= maximum;
}

static bool clock_valid(AnimationClock clock) {
    return clock.ticks <= UINT64_MAX/2 && in_range(clock.remainder, 0, NPC_TICK_SECONDS);
}

static bool item_valid(const GameData *game, int type) {
    return type == -1 || campaign_item(game, (unsigned)type) != NULL;
}

static bool name_valid(const char name[17]) {
    bool visible = false;
    for (unsigned i = 0; i < 17; ++i) {
        unsigned c = (unsigned char)name[i];
        if (!c) return visible;
        if (c < 32 || c > 126) return false;
        if (c != ' ') visible = true;
    }
    return false;
}

static bool divine_active(const DivineState *d) {
    return d->bless_until || d->aid_until || d->prayer_until || d->hidden_until || d->aid_hp || d->fortified;
}

static bool divine_valid(const DivineState *d,uint64_t tick) {
    uint64_t times[]={d->bless_until,d->aid_until,d->prayer_until,d->hidden_until};
    unsigned durations[]={6,21,20,6};
    for (unsigned i=0;i<4;++i)
        if (times[i] && (times[i]<=tick || times[i]-tick>durations[i]*1080)) return false;
    return d->aid_hp<=65535 && (!d->aid_hp || d->aid_until);
}

static bool senses_active(const CampaignMember *pc) {
    for (unsigned i=0;i<SENSE_COUNT;++i) if (pc->sense_until[i]) return true;
    return pc->invisible;
}

static bool hands_active(const CampaignMember *pc) {
    if (pc->drain_hp || pc->drain_until) return true;
    for (unsigned i=0;i<2;++i) {
        int id=pc->inventory[HAND_RIGHT+i];
        if ((id>=HAND_CHILL && id<=HAND_LICH) || pc->magic_until[i]
            || pc->draw_until[i] || pc->draw_bonus[i]) return true;
    }
    return false;
}

static bool hands_valid(const CampaignMember *pc,uint64_t tick) {
    if (!pc->hp && hands_active(pc)) return false;
    if (!!pc->drain_hp!=!!pc->drain_until || pc->drain_hp>66 ||
        (pc->drain_until && (pc->drain_until<=tick || pc->drain_until-tick>10800))) return false;
    for (unsigned i=0;i<CAMPAIGN_SLOTS;++i)
        if (i!=HAND_RIGHT && i!=HAND_LEFT && pc->inventory[i]>=HAND_CHILL && pc->inventory[i]<=HAND_LICH)
            return false;
    for (unsigned i=0;i<2;++i) {
        int id=pc->inventory[HAND_RIGHT+i];
        uint64_t until=pc->magic_until[i];
        unsigned minutes=id==HAND_CHILL ? 23 : id==HAND_FLAME ? 14 : id==HAND_VAMPIRIC ? 10 :
                         id==HAND_CLAWS || id==HAND_LICH ? 20 : 0;
        if (!!minutes!=!!until || (until && (until<=tick || until-tick>minutes*1080))) return false;
        if (id==HAND_CLAWS && (pc->inventory[HAND_RIGHT+1-i]!=id || pc->magic_until[1-i]!=until)) return false;
        if (id==HAND_VAMPIRIC && pc->drain_hp) return false;
        if (minutes && id!=HAND_CLAWS && pc->inventory[HAND_RIGHT+1-i]==id) return false;
        until=pc->draw_until[i];
        if (!!pc->draw_bonus[i]!=!!until || pc->draw_bonus[i]>7 || pc->draw_bonus[i]>=pc->attributes[i]
            || (until && (until<=tick || until-tick>20*1080))) return false;
    }
    return true;
}

static bool potion_active(const CampaignMember *pc) {
    return pc->fire_until || pc->giant_until || pc->speed_until;
}

static bool member_valid(const GameData *game, const CampaignMember *member, uint64_t tick) {
    if (!druid(member) && (member->form || member->spent_forms)) return false;
    if (!bard(member) && (member->verse_until || member->verse_ready)) return false;
    if ((member->plane_spent && !member->plane_until) || (member->plane_until &&
        (!member->negative_plane || member->plane_until<=tick || member->plane_until-tick>PLANE_TICKS))) return false;
    if (!!member->strength_loss!=!!member->strength_recovery || member->strength_loss>25 ||
        (member->strength_loss && (member->strength_recovery<=tick || member->strength_recovery-tick>86400)))
        return false;
    const uint64_t timers[]={member->fire_until,member->giant_until,member->speed_until};
    for (unsigned i=0;i<3;++i)
        if (timers[i] && (member->hp<=0 || timers[i]<=tick || timers[i]-tick>8*10800)) return false;
    if ((member->giant_bonus && !member->giant_until) || member->giant_bonus>19
        || member->giant_bonus+member->draw_bonus[STRENGTH]>=member->attributes[STRENGTH]) return false;
    if (!hands_valid(member,tick) || (!member->hp && senses_active(member))) return false;
    static const unsigned limit[SENSE_COUNT]={200,300,1,10,20,2};
    for (unsigned i=0;i<SENSE_COUNT;++i) {
        uint64_t end=member->sense_until[i];
        if (end && (end<=tick || end-tick>(i==SENSE_ENEMIES ? 1800 : limit[i]*1080))) return false;
    }
    if (!divine_valid(&member->divine,tick) || (!member->hp && divine_active(&member->divine))) return false;
    if (!name_valid(member->name) || member->max_hp < 1 || member->hp < 0 || member->hp > member->max_hp
        || member->race >= CREATION_RACES || member->sex > 1 || member->alignment >= CREATION_ALIGNMENTS
        || member->portrait_offset < -1 || member->portrait_offset >= 4*PORTRAIT_SEX_STRIDE
        || (member->portrait_offset >= 0
            && game->portrait_base + (unsigned)member->portrait_offset >= game->resources[1].count)
        || member->exceptional_strength > 100 || member->base_exceptional_strength > 100
        || !member->levels[0] || member->base_armor_class < -128 || member->base_armor_class > 127
        || (member->conditions & ~0x1c00u) || (!member->hp && (member->conditions || member->negative_plane))
        || (member->hp && member->drained_fatal)
        || (member->slow_poison_until && (!(member->conditions & POISONED)
            || member->slow_poison_until <= tick || member->slow_poison_until > tick+20*1080))
        || (member->haste_until && (!member->hp || member->haste_until <= tick
            || member->haste_until-tick > 23*1080))
        || member->stoneskin>14
        || (!member->hp && (member->shield_until || member->scales_until || member->stoneskin))
        || (member->shield_until && (member->shield_until<=tick || member->shield_until-tick>100*1080))
        || (member->scales_until && (member->scales_until<=tick || member->scales_until-tick>200*10800))
        || member->spell_armor > 28
        || (member->blur_until && member->blur_until <= tick)
        || member->blur_until > tick+30*1080) return false;
    for (unsigned i = 0; i < ATTRIBUTES; ++i)
        if ((!member->attributes[i] && i != CONSTITUTION) || member->attributes[i] > 25
            || !member->base_attributes[i] || member->base_attributes[i] > 25) return false;
    unsigned classes = 0;
    bool end = false;
    for (unsigned i = 0; i < PARTY_CLASSES; ++i) {
        unsigned id = member->classes[i], level = member->levels[i];
        if (!level) {
            if (id != 255 || member->experience[i]) return false;
            end = true;
        } else {
            if (id==DRUID_ID && !i && game->druid_mode && druid(member) && level<=DRUID_CAP) continue;
            if (id==BARD_ID && i==0 && game->bard_mode && bard(member) && level<=20) continue;
            if (end || id >= 6 || level > 20 || (classes & (1u << id))) return false;
            classes |= 1u << id;
        }
    }
    for (unsigned i = 0; i < PARTY_HANDS; ++i)
        if (member->hand_ready[i] > tick+UINT16_MAX) return false;
    for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i)
        if (!item_valid(game, member->inventory[i])) return false;
    return true;
}

/* A roster ID follows the original template across formation changes.
   HP, gear and experience may evolve independently. A dismissed record
   cannot retain a second copy of transferred or dropped possessions. */
static bool companion_valid(const GameData *game, const Campaign *campaign,
                            const CampaignMember *member, unsigned id, bool departed) {
    CampaignMember original;
    if (!campaign_supported_companion(id) || !member_valid(game, member, campaign->combat_tick)
        || !campaign_template(game, id, &original)
        || memcmp(member->name,original.name,sizeof(member->name))
        || (member->portrait_offset != original.portrait_offset
            && (departed || !campaign_flag(campaign,60) || campaign_flag(campaign,61)
                || id == 5 || id == 8 || id == 4
                || member->portrait_offset != original.portrait_offset+2*PORTRAIT_SEX_STRIDE))
        || member->sex != original.sex || member->race != original.race
        || memcmp(member->classes, original.classes, sizeof(member->classes))) return false;
    if (!departed) return true;
    if (campaign->waiting_mask & (1u<<id))
        return id!=8 && member->hp>0 && !campaign_flag(campaign,15+id);
    if (member->strength_loss || member->shield_until || member->scales_until || member->stoneskin || divine_active(&member->divine) || hands_active(member) || senses_active(member)) return false;
    if (potion_active(member) || member->identified || member->spell_armor || member->blur_until || member->haste_until) return false;
    for (unsigned hand = 0; hand < PARTY_HANDS; ++hand)
        if (member->hand_ready[hand]) return false;
    for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i)
        if (member->inventory[i] != -1) return false;
    return true;
}

static bool companions_valid(const GameData *game, const Campaign *campaign) {
    unsigned count = campaign_size(campaign);
    if (!roster_valid(campaign,count)) return false;
    unsigned active = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (!campaign->companion[i]) {
            if (!member_valid(game,&campaign->party[i],campaign->combat_tick)
                || !campaign_founder_valid(game,&campaign->party[i])) return false;
            continue;
        }
        unsigned id = campaign->companion[i]-1;
        active |= 1u << id;
        if (!companion_valid(game,campaign,&campaign->party[i],id,false)) return false;
    }
    if (!active && !campaign->departed_mask) return true;
    for (unsigned id = 0; id < PARTY_TEMPLATES; ++id) {
        unsigned bit = 1u << id;
        if (campaign_flag(campaign,4+id) != ((active & bit) != 0)) return false;
        unsigned decline = campaign_decline_flag(id);
        if ((active & bit) && (campaign_flag(campaign,15+id)
            || (decline && campaign_flag(campaign,decline)))) return false;
        if (id == 2 && ((active | campaign->departed_mask) & bit)) {
            /* Only Classic's permanent replacement sets Mischa's flag 17.
               A living tavern guest keeps his equipment and can return. */
            bool permanent = (campaign->departed_mask & bit) && !(campaign->waiting_mask & bit);
            if (!campaign_flag(campaign,48) || !campaign_flag(campaign,65)
                || campaign_flag(campaign,17) != permanent) return false;
        }
        if (!(campaign->departed_mask & bit)) continue;
        const CampaignMember *member = &campaign->departed[id];
        /* Portal disappearances also set the unavailable bit on living members. */
        bool portal = (id==4 || id==5 || id==8) && campaign_flag(campaign,146)
                   && !(campaign->waiting_mask & bit);
        if (!companion_valid(game,campaign,member,id,true)
            || (id != 2 && !portal && campaign_flag(campaign,15+id) && member->hp > 0)) return false;
    }
    return true;
}

static bool position_valid(const GdMap *map, uint32_t x, uint32_t y) {
    return (x >> 16) < map->width && (y >> 16) < map->height;
}

static bool actor_valid(NpcActor *actor, const GameData *game, const GdPlacement *record,
                        const GdMap *map, unsigned ordinal, unsigned level) {
    NpcActor original = npc_actor_for_placement(game, record, ordinal);
    if (actor->record_offset != record->record_offset || actor->heading > 7
        || actor->gait > ((record->type_id == 8 && actor->phase == NPC_RELOCATING) ? 5u : 3u)
        || actor->phase > (record->type_id == 8 ? NPC_RANGED_RECOVER : NPC_COMMITTED)
        || actor->disposition > NPC_RELEASED
        || actor->disposition == NPC_SURRENDERED || actor->hp < 0
        || (record->in_bounds ? !position_valid(map, actor->x_fixed, actor->y_fixed)
                              : actor->x_fixed != record->x_fixed || actor->y_fixed != record->y_fixed))
        return false;
    actor->def = original.def;
    /* Older saves have the untouched noncombatant row. A dead
       hostile is distinct. Migrate only the exact old shape and use a
       separate deterministic roll so a reload cannot advance combat RNG. */
    unsigned type=record->type_id;
    if (record->in_bounds && village_walker(level,type,actor))
        return actor->disposition==NPC_NONCOMBATANT && !actor->hp && !actor->awake &&
            actor->phase==NPC_IDLE && !actor->slowed && !actor->held && !actor->turned &&
            actor->wait<=actor->def.delay && actor->wildlife_tick<=24;
    if (actor->wildlife_tick) {
        unsigned limit=wildlife_lifetime(type);
        return limit && record->in_bounds && actor->def.initial_flags==4 &&
            (actor->wildlife_tick==UINT8_MAX || actor->wildlife_tick<=limit) &&
            actor->heading==original.heading && actor->disposition==NPC_NONCOMBATANT &&
            !actor->hp && !actor->wait && !actor->gait && !actor->awake && actor->phase==NPC_IDLE &&
            !actor->slowed && !actor->held && !actor->turned;
    }
    if (actor->def.supported && (type==NPC_ALBINO || type==NPC_HELLHOUND || type==NPC_PYRE || type==NPC_LIVING_WALL)) {
        if (actor->disposition==NPC_NONCOMBATANT) {
            if (actor->hp || actor->phase!=NPC_IDLE || actor->wait || actor->gait || actor->turned ||
                actor->held || actor->slowed || actor->heading!=original.heading ||
                actor->x_fixed!=original.x_fixed || actor->y_fixed!=original.y_fixed ||
                actor->awake!=original.awake || actor->alternate_hit!=original.alternate_hit) return false;
            actor->hp=original.hp;
            actor->disposition=NPC_HOSTILE;
        }
        if (actor->disposition!=NPC_HOSTILE || actor->phase==NPC_RECOVER) return false;
        /* An aligned grid stride can change position, never facing. */
        if (type==NPC_LIVING_WALL && (actor->phase==NPC_HIT || actor->heading!=original.heading)) return false;
    }
    if (actor->turned) {
        const uint8_t *npc=campaign_npc(game,record->type_id);
        if (!npc || !(npc[0x3a]&32) || !actor->def.supported || actor->hp<=0
            || actor->disposition!=NPC_HOSTILE) return false;
    }
    if ((actor->slowed || actor->held) && (!actor->def.supported || actor->disposition!=NPC_HOSTILE
        || record->type_id==15 || (actor->held && (record->type_id==8 || actor->wait>43200)))) return false;
    /* Before v6 the banshee was an inert placement. Restore its special
       standing attack without rolling HP or changing any other actor. */
    if (record->type_id==15 && actor->def.supported) {
        if (actor->x_fixed!=record->x_fixed || actor->y_fixed!=record->y_fixed) return false;
        if (actor->disposition==NPC_NONCOMBATANT && !actor->hp && actor->phase==NPC_IDLE && !actor->wait) {
            actor->disposition=NPC_HOSTILE;
            actor->hp=1;
        }
        return actor->disposition==NPC_HOSTILE && actor->hp==1 && actor->gait<actor->def.walk_frames;
    }
    if (!actor->def.supported)
        return actor->disposition == NPC_NONCOMBATANT && actor->hp == 0
            && actor->x_fixed == record->x_fixed && actor->y_fixed == record->y_fixed;
    if (record->type_id == 8) {
        bool released=actor->phase==NPC_RECOVER || actor->phase==NPC_SPECIAL_RECOVER
            || actor->phase==NPC_RANGED_RECOVER;
        if (actor->hp > (int)actor->def.hit_dice*8 || actor->phase == NPC_COMMITTED
            || actor->wait > (released ? relic_recovery(actor) : npc_delay(actor,NPC_RECOVERY_TICKS))) return false;
        if (actor->disposition == NPC_NONCOMBATANT)
            return actor->phase == NPC_IDLE && !actor->gait && !actor->wait
                && actor->x_fixed == record->x_fixed && actor->y_fixed == record->y_fixed;
        return actor->disposition == NPC_HOSTILE;
    }
    return actor->disposition != NPC_NONCOMBATANT && actor->hp <= (int)actor->def.hit_dice*8
        && actor->gait < actor->def.walk_frames;
}

static bool opening_valid(SavedAdventure *state, const GameData *game, const GdMap *map) {
    for (unsigned i = 0; i < map->placement_count; ++i) {
        const GdPlacement *record = &map->placements[i];
        if (record->kind != GD_PLACEMENT_NPC || record->type_id != 9 || !record->in_bounds) continue;
        const NpcActor *actor = &state->opening;
        if (!actor_valid(&state->opening, game, record, map, i, state->level)
            || (actor->x_fixed >> 16) > 24 || (actor->y_fixed >> 16) != 7
            || state->campaign.assassin_hp > (int)actor->def.hit_dice*8) return false;
        if (!state->campaign.arrived) for (unsigned j = 0; j < CAMPAIGN_DROPS; ++j) {
            GdPlacement *loot = &state->loot[j];
            if (state->campaign.assassin_hp > 0) {
                if (!loot->hidden || loot->x_fixed || loot->y_fixed) return false;
            } else if (!position_valid(map, loot->x_fixed, loot->y_fixed)) return false;
            loot->kind = GD_PLACEMENT_OBJECT;
            loot->type_id = (uint16_t)campaign_drop_types[j];
            loot->in_bounds = state->campaign.assassin_hp <= 0;
        }
        return true;
    }
    return false;
}

static bool change_valid(const WorldChange *change, const GameData *game, const GdMap *map) {
    unsigned resource;
    uint32_t key = change->cell_or_record;
    switch (change->kind) {
    case WORLD_CELL_MATERIAL:
        return key < map->width*map->height && change->value < 64 && map->door_by_cell[key] < 0;
    case WORLD_EVENT_FLAGS:
        for (unsigned i = 0; i < map->event_columns[map->width]; ++i) {
            const GdCellEvent *event = &map->events[i];
            if (event->record_offset == key) {
                unsigned mask = event->raw[0] == 3 ? 4u : event->raw[0] == 2 ? 1u : 0u;
                /* One-shot switches can only progress from enabled to flipped
                   and disabled. The paired spinner can only lose enable. */
                unsigned area = change->area_id, x = event->raw[5], y = event->raw[4];
                if (event->raw[0] == 2 && ((area == 10 && x == 93 && y == 8)
                    || (area == 12 && x == 32 && y == 4) || (area == 13 && x == 39 && y == 10)
                    || (area == 23 && x == 12 && y == 42)))
                    return change->value == ((event->raw[1] ^ 1u) & ~4u);
                if (area == 12 && event->raw[0] == 6 && x == 38 && y == 7)
                    return change->value == (event->raw[1] & ~4u);
                if ((change->area_id == 6 || change->area_id == 29) && event->raw[0] == 2) mask |= 4;
                if ((change->area_id == 4 || change->area_id == 6) && event->raw[0] == 6) mask = 4;
                if ((change->area_id <= 7
                     || change->area_id == 9 || change->area_id == 14 || change->area_id == 31
                     || change->area_id == 18 || change->area_id == 8 || change->area_id == 10)
                    && event->raw[0] == 4)
                    return change->value == (event->raw[1] & ~4u);
                return mask && !((event->raw[1] ^ change->value) & ~mask);
            }
        }
        return false;
    case WORLD_OBJECT_TAKEN:
        for (unsigned i = 0; i < map->placement_count; ++i) {
            const GdPlacement *item = &map->placements[i];
            if (item->record_offset == key)
                return item->kind == GD_PLACEMENT_OBJECT && item->in_bounds && change->value == 1
                    && gd_placement_sprite(game, item, NULL, &resource);
        }
        return false;
    }
    return false;
}

static bool area_valid(SavedAdventure *state, GameData *game, const GdMap *map, unsigned level) {
    if (level == state->level && (!in_range(state->x, 0, map->width) || state->x == map->width
                               || !in_range(state->y, 0, map->height) || state->y == map->height)) return false;
    if (level == campaign_start.level && !opening_valid(state, game, map)) return false;
    NpcArea *area = &state->npcs.areas[level];
    if (area->initialized) {
        if (level == campaign_start.level || area->entry_hour > 23
            || !in_range(area->elapsed, 0, NPC_TICK_SECONDS)) return false;
        unsigned count = 0;
        while (count < map->placement_count && map->placements[count].kind == GD_PLACEMENT_NPC) ++count;
        if (count != area->count) return false;
        /* Movie 7 sets 37 outside area 12. Until reentry the saved group
           is still inert. Afterwards all eight use the type 1 definition. */
        int converted = -1;
        for (unsigned i = 0; i < count; ++i) {
            GdPlacement record = map->placements[i];
            if (level == 12 && record.type_id == 78) {
                NpcDisposition status = area->actors[i].disposition;
                bool active = status == NPC_HOSTILE;
                if (status != NPC_NONCOMBATANT && !active) return false;
                if (converted != -1 && active != converted) return false;
                converted = active;
                bool eligible = campaign_flag(&state->campaign,37);
                if ((active && !eligible) || (state->level == 12 && eligible != active)) return false;
                if (active) record.type_id = 1;
            }
            if (level == 29 && record.type_id == 8) {
                NpcActor *boss = &area->actors[i];
                bool revealed = campaign_flag(&state->campaign,58);
                if (boss->disposition != (revealed ? NPC_HOSTILE : NPC_NONCOMBATANT)
                    || campaign_flag(&state->campaign,81) != (revealed && !boss->hp)) return false;
            }
            if (!actor_valid(&area->actors[i], game, &record, map, i, level)) return false;
        }
    } else if (level == state->level && level != campaign_start.level) return false;

    size_t doors_found = 0;
    for (size_t i = 0; i < state->world.count; ++i) {
        const WorldDoor *door = &state->world.doors[i];
        if (door->area_id != level) continue;
        unsigned j = 0;
        while (j < map->door_count && map->doors[j].record_offset != door->original_record_id) ++j;
        if (j == map->door_count) return false;
        ++doors_found;
    }
    if (doors_found != map->door_count) return false;
    for (size_t i = 0; i < state->world.change_count; ++i) {
        const WorldChange *change = &state->world.changes[i];
        if (change->area_id == level && !change_valid(change, game, map)) return false;
    }
    for (unsigned i = 0; i < state->drop_count; ++i) {
        const DroppedItem *drop = &state->drops[i];
        const GdPlacement *item = &drop->placement;
        unsigned resource;
        if (!item->hidden && drop->area == level
            && (!position_valid(map, item->x_fixed, item->y_fixed)
                || !gd_placement_sprite(game, item, NULL, &resource))) return false;
    }
    return true;
}

static bool note_explored(const Exploration *history, const ChartNote *n) {
    unsigned bit=n->y*CHART_SIDE+n->x;
    return n->level<CHART_AREAS && n->x<CHART_SIDE && n->y<CHART_SIDE && history->area[n->level]
        && (history->area[n->level][bit/8] & (1u<<(bit%8)));
}

static bool validate(SavedAdventure *state, GameData *game, unsigned version) {
    unsigned levels = game->levels.count;
    const Campaign *campaign = &state->campaign;
    bool nature=version==SAVE_DRUID_V1;
    if (nature!=druid_party(campaign) || (nature && (!game->druid_mode || game->game_id!=GD_STRAHD))) return false;
    bool extended=version==SAVE_BARD_V1;
    if (extended!=(!nature && bard_party(campaign)) || (extended && (!game->bard_mode || game->game_id!=GD_STRAHD))) return false;
    unsigned singers=0;
    for (unsigned i=0;i<campaign_size(campaign);i++) {
        const CampaignMember *pc=campaign->party+i;
        if (druid(pc) && (campaign->companion[i] || !druid_save_valid(game,pc))) return false;
        if (!bard(pc)) continue;
        if (campaign->companion[i] || !bard_save_valid(game,pc)) return false;
        if (pc->verse_until && (++singers>1 || !campaign_participates(pc) || pc->verse_until<=campaign->combat_tick ||
            pc->verse_until-campaign->combat_tick>VERSE_DURATION ||
            pc->verse_ready!=pc->verse_until+VERSE_COOLDOWN-VERSE_DURATION)) return false;
        if (pc->verse_ready && (pc->verse_ready<=campaign->combat_tick || pc->verse_ready-campaign->combat_tick>VERSE_COOLDOWN)) return false;
    }
    if (campaign->cursor_item > INT16_MAX+1u
        || (campaign->cursor_item && (!item_valid(game, (int)campaign->cursor_item-1)
                                     || !campaign_item_movable((int)campaign->cursor_item-1)))
        || (!campaign->cursor_item && campaign->cursor_identified)
        || state->level >= levels || state->member >= campaign_size(campaign)
        || (!campaign->arrived && state->level != campaign_start.level)
        || (campaign->arrived && campaign->assassin_hp > 0)
        || campaign->hour > 23 || !in_range(campaign->hour_elapsed, 0, CAMPAIGN_SECONDS_PER_HOUR)
        || campaign->next_hand >= campaign_size(campaign)*PARTY_HANDS || campaign->combat_tick > UINT64_MAX/2
        || campaign->spell_ready > campaign->combat_tick+64
        || !in_range(campaign->combat_remainder, 0, CAMPAIGN_TICK_SECONDS)
        || !isfinite(state->yaw) || fabs(state->yaw) > 1e9
        || !in_range(state->pitch, -1.1344640137963142, 1.1344640137963142)
        || !clock_valid(state->opening_clock)) return false;
    bool visit[MAX_AREAS] = {false};
    visit[state->level] = visit[campaign_start.level] = true;
    for (unsigned i=0;i<state->history.count;++i) {
        const ChartNote *n=state->history.notes+i;
        if (n->level>=levels || n->level>=CHART_AREAS || n->x>=CHART_SIDE || n->y>=CHART_SIDE ||
            (version<SAVE_FORMAT_MAP_PINS && !note_explored(&state->history,n))) return false;
        for (unsigned j=0;j<i;++j) {
            const ChartNote *m=state->history.notes+j;
            if (n->level==m->level && n->x==m->x && n->y==m->y) return false;
        }
        visit[n->level]=true;
    }
    for (unsigned i = 0; i < levels; ++i) {
        if (!clock_valid(state->animation[i])) return false;
        visit[i] |= state->npcs.areas[i].initialized;
    }
    bool expanded = campaign->departed_mask || campaign_size(campaign) > CAMPAIGN_FOUNDERS;
    ContainerOwners owners;
    if (!campaign_storage_valid(campaign,game) || !companions_valid(game,campaign)
        || (expanded && !campaign_owners(campaign,game,&owners))) return false;
    for (unsigned i=0; i<ORIGINAL_CONTAINERS; ++i) {
        unsigned mask=campaign->container_taken[i];
        if (mask >> game->original.container_size[i]) return false;
        for (unsigned j=0; mask; ++j,mask>>=1)
            if ((mask & 1) && (game->original.container_items[i][j]<0 || j<campaign->quiver_spent[i])) return false;
    }
    if (campaign->camp_contents_available) for (unsigned i = 0; i < CAMP_CONTAINERS; ++i)
        for (unsigned j = 0; j < CAMP_CONTAINER_SLOTS; ++j)
            if (!item_valid(game, campaign->camp_contents[i][j])) return false;

    for (size_t i = 0; i < state->world.count; ++i) {
        const WorldDoor *door = &state->world.doors[i];
        if (door->area_id >= levels || !in_range(door->fraction, 0, 1)
            || (door->moving && door->fraction == (door->target_open ? 1 : 0))) return false;
        visit[door->area_id] = true;
        for (size_t j = 0; j < i; ++j)
            if (state->world.doors[j].area_id == door->area_id
                && state->world.doors[j].original_record_id == door->original_record_id) return false;
    }
    for (size_t i = 0; i < state->world.change_count; ++i) {
        const WorldChange *change = &state->world.changes[i];
        if (change->area_id >= levels) return false;
        visit[change->area_id] = true;
        for (size_t j = 0; j < i; ++j) {
            const WorldChange *prior = &state->world.changes[j];
            if (prior->area_id == change->area_id && prior->kind == change->kind
                && prior->cell_or_record == change->cell_or_record) return false;
        }
    }
    for (unsigned i = 0; i < state->drop_count; ++i) {
        const DroppedItem *drop = &state->drops[i];
        if (drop->placement.hidden) continue;
        if (drop->area >= levels || !item_valid(game, drop->placement.type_id)) return false;
        if (expanded && !campaign_ground_owner(campaign,game,drop->placement.type_id,&owners)) return false;
        visit[drop->area] = true;
    }
    for (unsigned level = 0; level < levels; ++level) {
        if (!visit[level]) continue;
        GdMap map;
        if (!gd_load_map(game, level, &map)) return false;
        bool ok = area_valid(state, game, &map, level);
        for (unsigned i=0;i<state->history.count;++i) {
            const ChartNote *n=state->history.notes+i;
            if (n->level==level && (n->x>=map.width || n->y>=map.height)) ok=false;
        }
        gd_free_map(&map);
        if (!ok) return false;
    }
    return true;
}

static SaveResult read_payload(const char *directory, unsigned slot, SaveCodec *codec, uint32_t *fingerprint) {
    char path[SAVE_PATH_SIZE];
    if (!slot_path(directory, slot, path)) return SAVE_DIRECTORY;
    SaveResult status = file_status(path);
    if (status != SAVE_OCCUPIED) return status;
    FILE *file = open_read(path);
    if (!file) return SAVE_IO;
    uint8_t header[HEADER_SIZE];
    SaveResult result = SAVE_CORRUPT;
    if (fread(header, 1, sizeof(header), file) == sizeof(header) && !memcmp(header, signature, sizeof(signature))) {
        size_t length = (size_t)little_endian(header+12, 4, 0, true);
        codec->version = (unsigned)little_endian(header+8, 4, 0, true);
        if (codec->version < SAVE_FORMAT || (codec->version > SAVE_FORMAT_THAC0 && codec->version!=SAVE_BARD_V1 && codec->version!=SAVE_DRUID_V1)) result = SAVE_VERSION;
        else if (length && length <= MAX_PAYLOAD) {
            codec->bytes = malloc(length);
            if (!codec->bytes) result = SAVE_MEMORY;
            else if (fread(codec->bytes, 1, length, file) == length && fgetc(file) == EOF
                && (crc32(UINT32_MAX, codec->bytes, length) ^ UINT32_MAX) == little_endian(header+16, 4, 0, true)) {
                codec->size = length;
                codec->reading = true;
                *fingerprint = (uint32_t)little_endian(header+20, 4, 0, true);
                result = SAVE_OK;
            }
        }
    }
    if (ferror(file)) result = SAVE_IO;
    if (fclose(file)) result = SAVE_IO;
    if (result != SAVE_OK) { free(codec->bytes); codec->bytes = NULL; }
    return result;
}

static bool has_hand_effects(const Campaign *campaign) {
    for (unsigned i=0; i<campaign_size(campaign); ++i)
        if (hands_active(&campaign->party[i])) return true;
    return false;
}

static bool has_exploration_effects(const SavedAdventure *state) {
    for (unsigned i=0; i<campaign_size(&state->campaign); ++i)
        if (senses_active(&state->campaign.party[i])) return true;
    for (size_t i=0; i<state->world.count; ++i)
        if (state->world.doors[i].seal_changed) return true;
    return false;
}

/* Probe both layouts against the entire checksummed payload. A valid
   prefix alone cannot distinguish them. Never guess on ambiguous data.
   The caller still validates the decoded world before loading it. */
static bool decode_payload(SaveCodec codec, unsigned levels, SavedAdventure *state) {
    SaveCodec trial=codec;
    adventure_fields(&codec,state,levels);
    bool valid=!codec.failed && codec.offset==codec.size;
    if (!shared_version(codec.version)) return valid;

    SavedAdventure other={0};
    trial.standalone=true;
    adventure_fields(&trial,&other,levels);
    bool standalone=!trial.failed && trial.offset==trial.size &&
        (trial.version==SAVE_FORMAT_NOTES ? has_hand_effects(&other.campaign) : has_exploration_effects(&other));
    if (standalone && !valid) {
        save_free(state);
        *state=other;
    } else save_free(&other);
    return valid!=standalone;
}

SaveSlot save_peek(const char *directory, unsigned slot, unsigned levels) {
    SaveSlot summary = {0};
    SaveCodec codec = {0};
    uint32_t fingerprint;
    summary.status = read_payload(directory, slot, &codec, &fingerprint);
    if (summary.status == SAVE_OK) {
        SavedAdventure state = {0};
        if (shared_version(codec.version))
            codec.failed=!decode_payload(codec,levels,&state);
        else prefix_fields(&codec, &state);
        unsigned count = campaign_size(&state.campaign);
        if (codec.failed || state.campaign.hour > 23 || state.level >= MAX_AREAS)
            summary.status = SAVE_CORRUPT;
        for (unsigned i = 0; i < count; ++i)
            if (!name_valid(state.campaign.party[i].name)) summary.status = SAVE_CORRUPT;
        if (summary.status == SAVE_OK) {
            summary.hour = state.campaign.hour;
            summary.level = state.level;
            summary.count = count;
            for (unsigned i = 0; i < count; ++i)
                memcpy(summary.names[i], state.campaign.party[i].name, sizeof(summary.names[i]));
        }
        save_free(&state);
        free(codec.bytes);
    }
    return summary;
}

#include "notebook_io.h"

SaveResult save_read(const char *directory,unsigned slot,GameData *game,SavedAdventure *out) {
    return save_read_book(directory,slot,game,out,NULL);
}

SaveResult save_read_book(const char *directory,unsigned slot,GameData *game,SavedAdventure *out,Notebook *book) {
    SaveCodec codec = {0};
    uint32_t fingerprint;
    SaveResult result = read_payload(directory, slot, &codec, &fingerprint);
    if (result != SAVE_OK) return result;
    SavedAdventure state = {0};
    if (codec.version==SAVE_DRUID_V1 && (!game->druid_mode || game->game_id!=GD_STRAHD)) result=SAVE_BARD;
    else if (codec.version==SAVE_BARD_V1 && (!game->bard_mode || game->game_id!=GD_STRAHD)) result=SAVE_BARD;
    else if (game_fingerprint(game) != fingerprint) result = SAVE_DATA;
    else if (!decode_payload(codec,game->levels.count,&state) || !validate(&state,game,codec.version))
        result=SAVE_INVALID;
    if (book && result==SAVE_OK) book_load(book,directory,slot,codec);
    free(codec.bytes);
    if (result == SAVE_OK) *out = state;
    else save_free(&state);
    return result;
}

/* Unused slots normally contain the all-zero initializer. An explicitly
   emptied inventory is also acceptable. Refuse to silently omit a live
   record or its possessions if its owner/roster bit was lost. */
static bool vacant(const CampaignMember *member) {
    if (member->name[0] || member->max_hp || member->hp || member->identified) return false;
    int empty = member->inventory[0];
    if (empty != 0 && empty != -1) return false;
    for (unsigned i = 1; i < CAMPAIGN_SLOTS; ++i)
        if (member->inventory[i] != empty) return false;
    return true;
}

SaveResult save_write(const char *directory, unsigned slot, bool overwrite, GameData *game, SavedAdventure *state) {
    for (unsigned i = campaign_size(&state->campaign); i < PARTY_CAPACITY; ++i)
        if (!vacant(&state->campaign.party[i])) return SAVE_INVALID;
    for (unsigned id = 0; id < PARTY_TEMPLATES; ++id)
        if (!(state->campaign.departed_mask & (1u << id)) && !vacant(&state->campaign.departed[id]))
            return SAVE_INVALID;
    if (!state->campaign.active || !state->animation || state->campaign.cursor_item > INT16_MAX+1u
        || (!state->campaign.cursor_item && state->campaign.cursor_identified)
        || (state->npcs.areas && state->npcs.count != game->levels.count)) return SAVE_INVALID;
    char path[SAVE_PATH_SIZE], temporary[SAVE_PATH_SIZE];
    if (!slot_path(directory, slot, path)) return SAVE_DIRECTORY;
    SaveResult status = file_status(path);
    if (status != SAVE_EMPTY && (status != SAVE_OCCUPIED || !overwrite)) return status;
    /* Use the oldest complete layout that represents the current container state. */
    unsigned version = SAVE_FORMAT_SENSES;
    for (unsigned i=0; i<ORIGINAL_CONTAINERS && version!=SAVE_FORMAT_STORAGE; ++i) {
        if (state->campaign.container_taken[i]) version = SAVE_FORMAT_CONTAINERS;
        for (unsigned j=0; j<CAMP_CONTAINER_SLOTS; ++j)
            if (state->campaign.stored[i][j]) version = SAVE_FORMAT_STORAGE;
    }
    /* Old readers require every note to be on explored ground. Only opt
       into the relaxed rule when a player has actually marked blank paper. */
    if (state->history.count>CHART_NOTES) return SAVE_INVALID;
    for (unsigned i=0;i<state->history.count;++i)
        if (!note_explored(&state->history,&state->history.notes[i])) version=SAVE_FORMAT_MAP_PINS;
    for (unsigned i=0;state->npcs.areas && i<state->npcs.count;++i) {
        const NpcArea *area=state->npcs.areas+i;
        if (area->initialized && (area->count>MAX_ACTORS || (area->count && !area->actors))) return SAVE_INVALID;
        if (area->initialized) for (unsigned j=0;j<area->count;++j)
            if (area->actors[j].wildlife_tick) { version=SAVE_FORMAT_WILDLIFE; break; }
    }
    if (state->campaign.waiting_mask) version=SAVE_FORMAT_TAVERN;
    for (unsigned i=0;i<campaign_size(&state->campaign);++i)
        if (potion_active(&state->campaign.party[i])) version=SAVE_FORMAT_POTIONS;
    for (unsigned i=0;i<PARTY_TEMPLATES;++i)
        if ((state->campaign.waiting_mask & (1u<<i)) && potion_active(&state->campaign.departed[i]))
            version=SAVE_FORMAT_POTIONS;
    for (unsigned i=0;i<11;++i) if (state->campaign.wand_spent[i]) version=SAVE_FORMAT_WANDS;
    /* Use the older encoding whenever the new state is absent. */
    for (unsigned i=0;i<PARTY_CAPACITY+PARTY_TEMPLATES;i++) {
        const CampaignMember *pc=i<PARTY_CAPACITY ? state->campaign.party+i : state->campaign.departed+(i-PARTY_CAPACITY);
        if (pc->retained_thac0) { version=SAVE_FORMAT_THAC0; break; }
        if (state->campaign.strahd_wrath_awakened || pc->plane_until) version=SAVE_FORMAT_WARD;
        if (version<SAVE_FORMAT_DRAIN && (pc->strength_loss || pc->strength_recovery)) version=SAVE_FORMAT_DRAIN;
    }
    if (state->world.count>MAX_DOORS || (state->world.count && !state->world.doors)) return SAVE_INVALID;
    if (druid_party(&state->campaign)) {
        if (!game->druid_mode || game->game_id!=GD_STRAHD) return SAVE_BARD;
        version=SAVE_DRUID_V1;
    } else if (bard_party(&state->campaign)) {
        if (!game->bard_mode || game->game_id!=GD_STRAHD) return SAVE_BARD;
        version=SAVE_BARD_V1;
    }
    SaveCodec codec = {.bytes = malloc(MAX_PAYLOAD), .size = MAX_PAYLOAD, .version = version};
    if (!codec.bytes) return SAVE_MEMORY;
    adventure_fields(&codec, state, game->levels.count);
    if (codec.failed) { free(codec.bytes); return SAVE_INVALID; }

    /* Check the same wire validation on write, without mutating the borrowed world. */
    SavedAdventure check = {0};
    SaveCodec reader = {.bytes = codec.bytes, .size = codec.offset, .version = version, .reading = true};
    adventure_fields(&reader, &check, game->levels.count);
    bool valid = !reader.failed && reader.offset == reader.size && validate(&check, game,version);
    save_free(&check);
    if (!valid) { free(codec.bytes); return SAVE_INVALID; }

    uint8_t header[HEADER_SIZE];
    memcpy(header, signature, sizeof(signature));
    little_endian(header+8, 4, version, false);
    little_endian(header+12, 4, codec.offset, false);
    little_endian(header+16, 4, crc32(UINT32_MAX, codec.bytes, codec.offset) ^ UINT32_MAX, false);
    little_endian(header+20, 4, game_fingerprint(game), false);
    FILE *file = open_temp(path, temporary);
    if (!file) { free(codec.bytes); return SAVE_IO; }
    bool ok = fwrite(header, 1, sizeof(header), file) == sizeof(header)
           && fwrite(codec.bytes, 1, codec.offset, file) == codec.offset;
    if (fflush(file)) ok = false;
    if (fclose(file)) ok = false;
    /* If the native bytes are identical, the atomic notebook rename is
       the sole commit point. Never risk a second failed native rename. */
    bool same=false;
    if (ok && state->writing && overwrite && status==SAVE_OCCUPIED) {
        FILE *old=open_read(path);
        if (old) {
            uint8_t block[4096];
            same=fread(block,1,sizeof header,old)==sizeof header && !memcmp(block,header,sizeof header);
            for (size_t pos=0;same && pos<codec.offset;pos+=sizeof block) {
                size_t n=codec.offset-pos;
                if (n>sizeof block) n=sizeof block;
                same=fread(block,1,n,old)==n && !memcmp(block,codec.bytes+pos,n);
            }
            same=same && fgetc(old)==EOF && !ferror(old);
            fclose(old);
        }
    }
    if (ok && state->writing) ok=book_store(path,&codec,state->writing);
    free(codec.bytes);
    SaveResult result = !ok ? SAVE_IO : same ? SAVE_OK : publish(temporary,path,overwrite);
    remove_temp(temporary);
    return result;
}
