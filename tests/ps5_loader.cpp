/*
 * Runs the finished PS5 app on an x86-64 Linux (tests/ps5_test.sh, in Docker): loads soundshaper.elf as the PS5 does, gives it the system
 * functions it imports, and presses the buttons it is told. Each screen that differs from the last is saved, as in tests/preview_main.c.
 *   ps5_loader <soundshaper.elf> <imports.txt> <out> [BUTTON...]
 * BUTTON is the app's name for it, or STICK_UP or STICK_DOWN. FAKE_FAIL names something that fails: screen, memory, buffers, pad, network,
 * server. FAKE_SERVER is a folder with the server's answers, the path's '/' and '?' as '_'.
 */
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <fstream>
#include <malloc.h>
#include <map>
#include <sstream>
#include <string>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static std::string out;
static char **presses;
static int press_count, press_at, reads, screens, shown = -1, pending, waited;
static uint8_t *screen_memory;
static size_t used, most;

[[noreturn]] static void end(const char *why)
{
    printf("== %s; %d screens; at most %zu KB of memory\n", why, screens, most / 1024);
    fflush(stdout);
    _exit(0);
}

static bool fails(const char *what)
{
    const char *f = getenv("FAKE_FAIL");
    return f && !strcmp(f, what);
}

/* The screen's own order of pixels, as ps5-native-app-boilerplate writes it, which was seen to be right on a PS5 */
static void save(int buffer)
{
    static uint32_t last[1920 * 1080], now[1920 * 1080];
    for (unsigned y = 0; y < 1080; y++)
        for (unsigned x = 0; x < 1920; x++)
        {
            uint32_t o = ((y << 4) & 0x70) ^ ((y << 5) & 0xf00) ^ ((y << 9) & 0x1000) ^ ((y << 8) & 0x4000) ^ ((x << 2) & 0xc) ^
                         ((x << 5) & 0x380) ^ ((x << 4) & 0x400) ^ ((x << 6) & 0x800) ^ ((x << 9) & 0xa000);
            memcpy(&now[y * 1920 + x], screen_memory + buffer * 0x1000000 + ((size_t)((y >> 7) * 15 + (x >> 7)) << 16) + o, 4);
        }
    if (screens && !memcmp(last, now, sizeof(now)))
        return;
    memcpy(last, now, sizeof(now));
    char path[1200];
    snprintf(path, sizeof(path), "%s/%02d.ppm", out.c_str(), screens++);
    FILE *f = fopen(path, "wb");
    if (!f)
        abort();
    fprintf(f, "P6 1920 1080 255\n");
    for (uint32_t p : now)
    {
        if (p >> 24 != 0xff)
            abort();
        fwrite(&p, 1, 3, f);
    }
    fclose(f);
}

extern "C"
{
    /* ---- The kernel, with FreeBSD's structures and numbers ---- */
    int *ps5___error() { return &errno; }
    int ps5_stat(const char *path, uint8_t *to)
    {
        struct stat st;
        if (stat(path, &st) < 0)
            return -1;
        memset(to, 0, 120);
        uint16_t mode = (uint16_t)st.st_mode;
        int64_t size = st.st_size;
        memcpy(to + 8, &mode, 2);
        memcpy(to + 72, &size, 8);
        return 0;
    }
    void *ps5_mmap(void *at, size_t size, int prot, int flags, int, long)
    {
        if (at || prot != 3 || flags != 0x1002)
            abort();
        return mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    /* FAKE_FAIL opendir, readdir (nothing in it), or folders (no way to list one) */
    void *ps5_opendir(const char *path)
    {
        struct stat st;
        if ((fails("opendir") || fails("folders")) && stat(path, &st) == 0)
            return errno = EPERM, nullptr;
        return opendir(path);
    }
    int ps5_open(const char *path, int flags, ...)
    {
        if (flags & ~0x20000)
            abort();
        struct stat st;
        if (fails("folders") && stat(path, &st) == 0 && S_ISDIR(st.st_mode))
            return errno = EPERM, -1;
        return open(path, O_RDONLY | (flags ? O_DIRECTORY : 0));
    }
    int ps5_close(int fd) { return close(fd); }
    /* A few at a time, in FreeBSD's structure, as the console's */
    int ps5_getdents(int fd, char *to, int size)
    {
        static DIR *dir;
        static int of = -1;
        if (of != fd)
            dir = fdopendir(dup(fd)), of = fd, rewinddir(dir);
        int at = 0;
        for (int i = 0; i < 5 && at + 264 < size; i++)
        {
            struct dirent *d = readdir(dir);
            if (!d)
                break;
            uint32_t file = 7;
            uint16_t length = (uint16_t)((8 + strlen(d->d_name) + 1 + 3) & ~3u);
            memcpy(to + at, &file, 4), memcpy(to + at + 4, &length, 2);
            to[at + 6] = (char)d->d_type, to[at + 7] = (char)strlen(d->d_name);
            strcpy(to + at + 8, d->d_name);
            at += length;
        }
        if (!at)
            closedir(dir), of = -1;
        return at;
    }
    int ps5_closedir(void *dir) { return closedir((DIR *)dir); }
    void *ps5_readdir(void *dir)
    {
        static uint8_t entry[264];
        struct dirent *d = readdir((DIR *)dir);
        if (!d || fails("readdir"))
            return 0;
        memset(entry, 0, sizeof(entry));
        entry[4] = 8, entry[5] = 1, entry[6] = d->d_type, entry[7] = (uint8_t)strlen(d->d_name);
        strcpy((char *)entry + 8, d->d_name);
        return entry;
    }
    int ps5___isthreaded = 1; /* so that ferror and the like are called, not read from FreeBSD's FILE */
    void ps5__init_env(void *) {}
    int ps5_sceKernelDebugOutText(int, const char *s) { return printf("%s", s); }
    int ps5_sceKernelSendNotificationRequest(uint32_t, void *r, size_t n, int)
    {
        if (n != 3120)
            abort();
        printf("message: %s\n", (char *)r + 45);
        return 0;
    }
    int ps5_usleep(unsigned us)
    {
        if (us >= 1000000)
            end("waits to be closed");
        return 0;
    }
    size_t ps5_sceKernelGetDirectMemorySize() { return 0x300000000; }
    int ps5_sceKernelAllocateDirectMemory(int64_t, int64_t end, size_t size, size_t align, int type, int64_t *at)
    {
        if (end != 0x300000000 || size != 0x2000000 || align != 0x200000 || type != 3)
            abort();
        *at = 0x200000;
        return fails("memory") ? (int)0x80020023 : 0;
    }
    int ps5_sceKernelMapDirectMemory(void **at, size_t size, int prot, int, int64_t physical, size_t)
    {
        if (physical != 0x200000 || prot != 0x33)
            abort();
        *at = screen_memory = (uint8_t *)mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        return 0;
    }

    /* ---- The pool of memory ---- */
    static void took(void *p) { if (p && (used += malloc_usable_size(p)) > most) most = used; }
    static void *check(void *space) { return space == (void *)0x5001 ? space : (abort(), space); }
    void *ps5_sceLibcMspaceCreate(const char *, void *base, size_t size, unsigned) { return base && size ? (void *)0x5001 : 0; }
    void *ps5_sceLibcMspaceMalloc(void *s, size_t n) { check(s); void *p = malloc(n); if (p) memset(p, 0xA5, n); took(p); return p; }
    void *ps5_sceLibcMspaceCalloc(void *s, size_t c, size_t n) { check(s); void *p = calloc(c, n); took(p); return p; }
    int ps5_sceLibcMspaceFree(void *s, void *p) { check(s); used -= malloc_usable_size(p); free(p); return 0; }
    void *ps5_sceLibcMspaceRealloc(void *s, void *p, size_t n)
    {
        check(s);
        used -= malloc_usable_size(p);
        void *q = realloc(p, n);
        took(q);
        return q;
    }

    /* ---- The user and the pad ---- */
    int ps5_sceSystemServiceHideSplashScreen() { return 0; }
    int ps5_sceUserServiceInitialize(void *) { return 0; }
    int ps5_sceUserServiceGetInitialUser(int *user) { return *user = 0x10000000, 0; }
    int ps5_scePadInit() { return 0; }
    int ps5_scePadOpen(int user, int type, int index, const void *)
    {
        if (user != 0x10000000 || type || index)
            abort();
        return fails("pad") ? (int)0x80920001 : 0x30c0700;
    }
    int ps5_scePadRead(int, uint8_t *record, int count)
    {
        static const struct { const char *name; uint32_t bit; } NAMES[] = {
            {"UP", 0x10}, {"DOWN", 0x40}, {"LEFT", 0x80}, {"RIGHT", 0x20}, {"CROSS", 0x4000}, {"CIRCLE", 0x2000}, {"SQUARE", 0x8000},
            {"TRIANGLE", 0x1000}, {"START", 8}, {"SELECT", 0x100000}, {"L", 0x400}, {"R", 0x800}, {"WAIT", 0}, {"STICK_UP", 0}, {"STICK_DOWN", 0},
            {"SYSTEM", 0x80004000}};
        if (count != 1)
            abort();
        /* Let go, no news, pressed, no news, and again */
        int turn = reads++ % 4;
        if (turn & 1)
            return 0;
        memset(record, 0, 120);
        record[4] = record[5] = record[6] = record[7] = 128;
        if (turn == 0)
            return 1;
        if (press_at >= press_count)
            return ++waited > 3 ? (end("done"), 0) : 1;
        const char *name = presses[press_at++];
        for (auto &n : NAMES)
            if (!strcmp(name, n.name))
            {
                memcpy(record, &n.bit, 4);
                if (!strncmp(name, "STICK", 5))
                    record[5] = name[6] == 'U' ? 0 : 255;
                return 1;
            }
        printf("no button %s\n", name);
        _exit(2);
    }

    /* ---- The screen ---- */
    int ps5_sceVideoOutOpen(int user, int, int, const void *) { return user != 0xff ? (abort(), 0) : fails("screen") ? (int)0x80290001 : 3; }
    int ps5_sceVideoOutSetFlipRate(int, int) { return 0; }
    void ps5_sceVideoOutSetBufferAttribute2(void *, uint64_t format, uint32_t tiling, uint32_t w, uint32_t h, uint64_t, uint32_t, uint64_t)
    {
        if (format != 0x8000000022000000 || tiling || w != 1920 || h != 1080)
            abort();
    }
    int ps5_sceVideoOutRegisterBuffers2(int, int, int, void **b, int n, void *, int, void *)
    {
        if (n != 2 || b[0] != screen_memory || b[4] != screen_memory + 0x1000000 || b[1] || b[2] || b[3] || b[5])
            abort();
        return fails("buffers") ? (int)0x80290009 : 0;
    }
    int ps5_sceVideoOutSubmitFlip(int, int buffer, unsigned mode, int64_t)
    {
        /* Never the one on the screen, nor before the last one is */
        if (mode != 1 || buffer == shown || pending)
            abort();
        save(shown = buffer);
        pending = 2;
        /* With no pad to end it */
        if (fails("pad") && ++waited > 5)
            end("runs without a pad");
        return 0;
    }
    int ps5_sceVideoOutIsFlipPending(int) { return pending > 0; }
    int ps5_sceVideoOutWaitVblank(int) { return pending ? pending-- : 0, 0; }

    /* ---- HTTP: FAKE_SERVER's files ---- */
    static std::string url, answer;
    static size_t answer_at;
    static int status;
    int ps5_sceNetPoolCreate(const char *, int, int) { return fails("network") ? (int)0x80410123 : 1; }
    int ps5_sceSslInit(size_t) { return 2; }
    int ps5_sceHttpInit(int net, int ssl, size_t) { return net == 1 && ssl == 2 ? 3 : (abort(), 0); }
    int ps5_sceHttpCreateTemplate(int http, const char *, int version, int) { return http == 3 && version == 2 ? 4 : (abort(), 0); }
    int ps5_sceHttpsSetSslCallback(int, void *, void *) { return 0; }
    int ps5_sceHttpSetResolveTimeOut(int, unsigned) { return 0; }
    int ps5_sceHttpSetConnectTimeOut(int, unsigned) { return 0; }
    int ps5_sceHttpSetSendTimeOut(int, unsigned) { return 0; }
    int ps5_sceHttpSetRecvTimeOut(int, unsigned) { return 0; }
    int ps5_sceHttpCreateConnectionWithURL(int, const char *, int) { return 5; }
    int ps5_sceHttpCreateRequestWithURL(int, int method, const char *u, uint64_t) { return method ? (abort(), 0) : (url = u, 6); }
    int ps5_sceHttpDeleteTemplate(int) { return 0; }
    int ps5_sceHttpDeleteConnection(int) { return 0; }
    int ps5_sceHttpDeleteRequest(int) { return 0; }
    int ps5_sceHttpSendRequest(int, const void *, size_t)
    {
        printf("GET %s\n", url.c_str());
        const char *folder = getenv("FAKE_SERVER");
        if (!folder || fails("server"))
            return (int)0x80431063;
        std::string name = url.substr(url.find('/', 8));
        for (char &c : name)
            if (c == '/' || c == '?')
                c = '_';
        std::ifstream f(std::string(folder) + "/" + name, std::ios::binary);
        std::stringstream s;
        s << f.rdbuf();
        answer = s.str(), answer_at = 0, status = f ? 200 : 404;
        return 0;
    }
    int ps5_sceHttpGetStatusCode(int, int *s) { return *s = status, 0; }
    int ps5_sceHttpGetResponseContentLength(int, int *known, uint64_t *n) { return *known = 0, *n = answer.size(), 0; }
    int ps5_sceHttpReadData(int, void *to, size_t n)
    {
        n = std::min(std::min(n, (size_t)1000), answer.size() - answer_at);
        memcpy(to, answer.data() + answer_at, n);
        answer_at += n;
        return (int)n;
    }
}

int main(int argc, char **argv)
{
    if (argc < 4)
        return 2;
    out = argv[3], presses = argv + 4, press_count = argc - 4;
    setvbuf(stdout, 0, _IOLBF, 0);
    std::map<std::string, std::string> names;
    std::ifstream list(argv[2]);
    for (std::string id, name; list >> id >> name;)
        names[id] = name;
    std::stringstream s;
    s << std::ifstream(argv[1], std::ios::binary).rdbuf();
    std::string file = s.str();
    auto *header = (Elf64_Ehdr *)file.data();
    auto *segment = (Elf64_Phdr *)(file.data() + header->e_phoff);
    uint64_t size = 0;
    for (int i = 0; i < header->e_phnum; i++)
        if (segment[i].p_type == PT_LOAD)
            size = std::max<uint64_t>(size, (segment[i].p_vaddr + segment[i].p_memsz + 0x3fff) & ~0x3fffull);
    auto *base = (uint8_t *)mmap(0, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    std::map<uint64_t, uint64_t> tag;
    for (int i = 0; i < header->e_phnum; i++)
        if (segment[i].p_type == PT_LOAD)
        {
            uint64_t from = segment[i].p_vaddr & ~0x3fffull, to = (segment[i].p_vaddr + segment[i].p_memsz + 0x3fff) & ~0x3fffull;
            mprotect(base + from, to - from, PROT_READ | PROT_WRITE);
            memcpy(base + segment[i].p_vaddr, file.data() + segment[i].p_offset, segment[i].p_filesz);
        }
    for (int i = 0; i < header->e_phnum; i++)
        if (segment[i].p_type == PT_DYNAMIC)
            for (auto *d = (Elf64_Dyn *)(base + segment[i].p_vaddr); d->d_tag; d++)
                tag.emplace(d->d_tag, d->d_un.d_val);
    for (auto [table, bytes] : {std::pair(tag[DT_RELA], tag[DT_RELASZ]), std::pair(tag[DT_JMPREL], tag[DT_PLTRELSZ])})
        for (uint64_t i = 0; i < bytes / sizeof(Elf64_Rela); i++)
        {
            auto *r = (Elf64_Rela *)(base + table) + i;
            uint64_t value = (uint64_t)base + r->r_addend;
            if (uint32_t n = ELF64_R_SYM(r->r_info))
            {
                std::string id = (char *)base + tag[DT_STRTAB] + ((Elf64_Sym *)(base + tag[DT_SYMTAB]))[n].st_name;
                std::string name = names[id.substr(0, id.find('#'))];
                void *at = dlsym(RTLD_DEFAULT, ("ps5_" + name).c_str());
                if (!at)
                    at = name == "atexit" ? (void *)atexit : name.rfind("sce", 0) == 0 ? 0 : dlsym(RTLD_DEFAULT, name.c_str());
                if (!at)
                    return printf("the app needs %s (%s), which is not here\n", name.c_str(), id.c_str()), 2;
                value = (uint64_t)at + r->r_addend;
            }
            memcpy(base + r->r_offset, &value, 8);
        }
    /* As the PS5 has it: the code cannot be read or changed, and the first tables cannot be changed any more */
    for (int i = 0; i < header->e_phnum; i++)
        if (segment[i].p_type == PT_LOAD && !(segment[i].p_flags & PF_W) && segment[i].p_flags)
            mprotect(base + (segment[i].p_vaddr & ~0x3fffull), (segment[i].p_filesz + 0x3fff) & ~0x3fffull,
                     segment[i].p_flags & PF_X ? PROT_EXEC | PROT_READ : PROT_READ);
        else if (segment[i].p_type == PT_GNU_RELRO)
            mprotect(base + segment[i].p_vaddr, segment[i].p_memsz, PROT_READ);
    static uint64_t parameters[4] = {1, (uint64_t)"eboot.bin"};
    ((void (*)(void *, void (*)()))(base + header->e_entry))(parameters, nullptr);
}
