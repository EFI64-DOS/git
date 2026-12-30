# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
from pathlib import Path
import sys
root=Path(sys.argv[1]).resolve()
if not (root/'GIT-VERSION-GEN').exists() or (root/'.git').exists():
    sys.exit("Expected private Git export")
def edit(name, before, after):
    f=root/name
    text=f.read_text()
    if after in text: return
    if before not in text: raise ValueError((name,before))
    f.write_text(text.replace(before,after))
edit('Makefile','"$(shell pwd)"','$(call edos_source_dir)')
edit('config.c','return getc_unlocked(conf->u.file);','return getc(conf->u.file);')
edit('config.c','\tflockfile(f);','\t/* Single-threaded configuration reader. */')
edit('config.c','\tfunlockfile(f);','\t/* getc handles its own stream lock. */')
edit('connect.c','static int git_tcp_connect_sock(char *host, int flags)\n{',
     'static int git_tcp_connect_sock(char *host, int flags)\n{\n\tdie("git:// transport unavailable, use https://"); return -1;')
edit('run-command.c','\t\tif (!*end)\n\t\t\tbreak;\n\t\tp = end + 1;', '''        strbuf_addstr(&buf, ".exe");
        if (is_executable(buf.buf))
            return strbuf_detach(&buf, NULL);
        if (!*end)
            break;
        p = end + 1;''')
edit('ident.c','struct hostent *he = gethostbyname(host);','struct hostent *he = NULL; /* use configured hostname */')
edit('run-command.c','git_env_bool("GIT_TEST_MAINT_AUTO_DETACH", true)','git_env_bool("GIT_TEST_MAINT_AUTO_DETACH", false)')
edit('builtin/gc.c','.detach_auto = 1,','.detach_auto = 0,')
edit('pager.c','#define DEFAULT_PAGER "less"','#define DEFAULT_PAGER "cat"')
# No default templates are installed. Explicit --template and configured
# directories still take precedence.
edit('setup.c','dir = system_path(DEFAULT_GIT_TEMPLATE_DIR);','dir = "";')
edit('git-compat-util.h','#ifdef CHECK_ASSERTION_SIDE_EFFECTS\n#undef assert','''int edos_git_open(const char *, int, ...);
int edos_git_mkdir(const char *, mode_t);
#define open(...) edos_git_open(__VA_ARGS__)
#define mkdir(...) edos_git_mkdir(__VA_ARGS__)
#ifdef CHECK_ASSERTION_SIDE_EFFECTS
#undef assert''')
edit('git-compat-util.h','#elif defined(__GNUC__) && !defined(NO_NORETURN)',
     '#elif (defined(__clang__) || defined(__GNUC__)) && !defined(NO_NORETURN)')
