#!/usr/bin/env python3
# tmp-fix-pty-cmd-b.py - insere shell_pty_intercept() antes do canal PTY
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read(); o=s
F=r'''/* Intercepta a linha ANTES de ela ir para o /bin/sh do PTY (shell CMD):
 * reboot/sair e start/run/shell sao tratados aqui; palavra inicial
 * desconhecida -> "nao conheco o comando" e a linha NUNCA chega ao
 * master; o resto (MINIX, rede, sonda, inet, pkgin...) vai inteiro
 * para o sh, cuja saida volta pelo master para o grid. */
static int shell_pty_intercept(struct app_window *window, const char *line)
{
    char cmd[CONSOLE_INPUT_MAX + 1]; char args[CONSOLE_INPUT_MAX + 1];
    const char *p = line; int slot = (int)(window - windows); size_t i;
    while (*p == ' ') p++;
    i = 0;
    while (p[i] != '\0' && p[i] != ' ' && i < sizeof(cmd) - 1) { cmd[i]=p[i]; i++; }
    cmd[i] = '\0';
    snprintf(args, sizeof(args), "%s", p + i);
    while (args[0] == ' ') memmove(args, args + 1, strlen(args));
    if (cmd[0] == '\0') return 0;
    if (strcmp(cmd,"reboot")==0||strcmp(cmd,"REBOOT")==0||
        strcmp(cmd,"sair")==0||strcmp(cmd,"SAIR")==0) {
        console_text_append_text(slot, "[reboot forcado...]\n");
        (void)desktop_reboot(RB_AUTOBOOT); return 1;
    }
    if (strcmp(cmd,"start")==0||strcmp(cmd,"run")==0||strcmp(cmd,"shell")==0) {
        char prog[CONSOLE_INPUT_MAX+1]; char pargs[CONSOLE_INPUT_MAX+1]; char *sp2;
        if (args[0]=='\0') {
            console_text_append_text(slot,"uso: start <programa> [parametros]\n");
            return 1;
        }
        snprintf(prog,sizeof(prog),"%s",args); sp2=strchr(prog,' ');
        if (sp2!=NULL) {
            *sp2='\0'; snprintf(pargs,sizeof(pargs),"%s",sp2+1);
            while (pargs[0]==' ') memmove(pargs,pargs+1,strlen(pargs));
        } else pargs[0]='\0';
        if (!shell_prog_exists(prog)) {
            console_text_append_text(slot,"nao conheco o comando: ");
            console_text_append_text(slot,prog);
            console_text_append_text(slot,"\n"); return 1;
        }
        { pid_t child=fork();
          if (child==0) {
            if (pargs[0]!='\0') execlp(prog,prog,pargs,(char*)NULL);
            else execlp(prog,prog,(char*)NULL);
            _exit(127);
          }
          if (child>0) {
            char note[CONSOLE_INPUT_MAX+64];
            snprintf(note,sizeof(note),"[start %s pid %d%s]\n",prog,(int)child,
                pargs[0]!='\0'?" (a correr)":"");
            console_text_append_text(slot,note);
          }
          dirty=1;
        }
        return 1;
    }
    {
        static const char *const known[] = {
            "ls","cat","ps","dir","sh","echo","kill","df","netstat","ping",
            "sonda","inet","rede","pkgin","girotron_pkgin","date","id",
            "whoami","hostname","pwd","cd","mkdir","rmdir","rm","cp","mv",
            "grep","head","tail","wc","sleep","uname","mount","umount",
            "reboot","poweroff","halt","sync","clear","env","vi","edit",
            "more","less",NULL };
        int k;
        for (k=0; known[k]!=NULL; k++)
            if (strcmp(cmd,known[k])==0) return 0;
        if (shell_prog_exists(cmd)||strncmp(cmd,"pkg_",4)==0||
            strncmp(cmd,"pkgin_",6)==0) return 0;
    }
    console_text_append_text(slot,"nao conheco o comando: ");
    console_text_append_text(slot,cmd);
    console_text_append_text(slot,"\n(use start/run/shell <programa> [params] para binarios)\n");
    dirty=1; return 1;
}

'''
a="/* ---------------- Canal PTY interactivo"
assert s.count(a)==1, s.count(a)
idx=s.index(a); s=s[:idx]+F+s[idx:]
assert s!=o
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("OK B: shell_pty_intercept inserido")
