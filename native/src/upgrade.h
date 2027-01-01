/* Included privately by unified.c. Never merge into an existing installation. */
#include <errno.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static bool wide_path(const char *s,wchar_t *out) {
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,out,SAVE_PATH_SIZE)>0;
}
static int path_kind(const char *path) {
    wchar_t p[SAVE_PATH_SIZE];
    if (!wide_path(path,p)) return -1;
    DWORD a=GetFileAttributesW(p);
    if (a==INVALID_FILE_ATTRIBUTES) {
        DWORD e=GetLastError();
        return e==ERROR_FILE_NOT_FOUND || e==ERROR_PATH_NOT_FOUND ? 0 : -1;
    }
    return (a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE)) ? -1 :
           (a&FILE_ATTRIBUTE_DIRECTORY) ? 2 : 1;
}
static bool claim(const char *path) {
    wchar_t p[SAVE_PATH_SIZE];
    return wide_path(path,p) && CreateDirectoryW(p,NULL);
}
static bool promote(const char *from,const char *to) {
    wchar_t a[SAVE_PATH_SIZE],b[SAVE_PATH_SIZE];
    return wide_path(from,a) && wide_path(to,b) && MoveFileW(a,b);
}
#else
#include <sys/stat.h>
static int path_kind(const char *path) {
    struct stat s;
    if (lstat(path,&s)) return errno==ENOENT ? 0 : -1;
    return S_ISREG(s.st_mode) ? 1 : S_ISDIR(s.st_mode) ? 2 : -1;
}
static bool claim(const char *path) { return mkdir(path,0700)==0; }
static bool promote(const char *from,const char *to) {
#ifdef __APPLE__
    return renamex_np(from,to,RENAME_EXCL)==0;
#else
    return path_kind(to)==0 && rename(from,to)==0;
#endif
}
#endif

static bool equal_files(const char *a,const char *b) {
    SDL_IOStream *x=SDL_IOFromFile(a,"rb"),*y=SDL_IOFromFile(b,"rb");
    bool same=false;
    if (x && y) {
        unsigned char u[8192],v[8192];
        for (;;) {
            size_t n=SDL_ReadIO(x,u,sizeof u);
            if (n!=SDL_ReadIO(y,v,sizeof v) || memcmp(u,v,n)) break;
            if (!n) {
                same=SDL_GetIOStatus(x)==SDL_IO_STATUS_EOF && SDL_GetIOStatus(y)==SDL_IO_STATUS_EOF;
                break;
            }
        }
    }
    if (x && !SDL_CloseIO(x)) same=false;
    if (y && !SDL_CloseIO(y)) same=false;
    return same;
}
typedef struct { const char *from,*to; int depth; bool verify; } Transfer;
static bool transfer_tree(Transfer t);
static SDL_EnumerationResult SDLCALL transfer_item(void *ctx,const char *dir,const char *entry) {
    (void)dir;
    Transfer *t=ctx;
    char a[SAVE_PATH_SIZE],b[SAVE_PATH_SIZE];
    if (!child(a,t->from,entry) || !child(b,t->to,entry)) return SDL_ENUM_FAILURE;
    int type=path_kind(a);
    bool ok=type==2 ? transfer_tree((Transfer){a,b,t->depth+1,t->verify})
            : type==1 && (t->verify ? path_kind(b)==1 : path_kind(b)==0 && SDL_CopyFile(a,b))
              && equal_files(a,b);
    return ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}
static bool transfer_tree(Transfer t) {
    return t.depth<=32 && path_kind(t.from)==2 &&
           (t.verify ? path_kind(t.to)==2 : claim(t.to)) &&
           SDL_EnumerateDirectory(t.from,transfer_item,&t);
}
static bool upgrade(const char *root,char *dest) {
    const char marker[]="MistEngine v0.3.0-beta.2\nSource: 0.3 (previous version unknown)\n";
    char staging[SAVE_PATH_SIZE],backup[SAVE_PATH_SIZE],seal[SAVE_PATH_SIZE];
    if (!SDL_CreateDirectory(root) || path_kind(root)!=2 || !child(dest,root,"Beta2")
        || !child(staging,root,"Beta2.partial") || !child(seal,dest,"Snapshot.txt")) return false;
    if (path_kind(dest)!=0) {
        if (path_kind(dest)!=2 || path_kind(seal)!=1) return false;
        size_t size=0;
        void *bytes=SDL_LoadFile(seal,&size);
        bool ok=bytes && size==sizeof marker-1 && !memcmp(marker,bytes,size);
        SDL_free(bytes);
        return ok;
    }
    if (!claim(staging) || !child(backup,staging,"Original") || !claim(backup)) return false;
    const char *parts[]={"Saves","Settings"};
    for (unsigned i=0;i<SDL_arraysize(names);++i) {
        char old[SAVE_PATH_SIZE],copy[SAVE_PATH_SIZE],work[SAVE_PATH_SIZE];
        if (!child(old,root,names[i]) || !child(copy,backup,names[i]) || !child(work,staging,names[i])) return false;
        if (path_kind(old)==0) continue;
        if (path_kind(old)!=2 || !claim(copy) || !claim(work)) return false;
        for (unsigned j=0;j<SDL_arraysize(parts);++j) {
            char a[SAVE_PATH_SIZE],b[SAVE_PATH_SIZE],c[SAVE_PATH_SIZE];
            if (!child(a,old,parts[j]) || !child(b,copy,parts[j]) || !child(c,work,parts[j])) return false;
            if (path_kind(a)==0) continue;
            if (!transfer_tree((Transfer){a,b,0,false}) || !transfer_tree((Transfer){b,c,0,false})
                || !transfer_tree((Transfer){a,b,0,true}) || !transfer_tree((Transfer){b,a,0,true})) return false;
        }
    }
    return child(seal,staging,"Snapshot.txt") && SDL_SaveFile(seal,marker,sizeof marker-1)
           && promote(staging,dest);
}
