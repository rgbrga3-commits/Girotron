import os

path = 'C:/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron_sonda/sonda.c'
with open(path, 'r') as f:
    content = f.read()

# 1. Fix the constants - replace TASKBAR_CLOCK_FORMAT with SONDA_CLOCK_FORMAT
content = content.replace('TASKBAR_CLOCK_FORMAT', 'SONDA_CLOCK_FORMAT')
content = content.replace('CONSOLE_CLIPBOARD_PATH', 'SONDA_CLIPBOARD_PATH')

# 2. Add missing constants after the last #include
includes_end = content.rfind('#include <unistd.h>')
if includes_end != -1:
    includes_end = content.find('\n', includes_end) + 1
    constants = '''

/* Constantes da sonda standalone */
#define SONDA_REPORT_MAX 32768
#define SONDA_BUDGET_RESERVE 512
#define SONDA_CHUNK_MAX 1024
#define SONDA_CONSOLE_EXCERPT 900
#define SONDA_CLIPBOARD_PATH "/var/run/girotron-clipboard.txt"
#define SONDA_CLIPBOARD_TMP "/var/run/girotron-clipboard.tmp"
#define SONDA_CLIPBOARD_NAME "sonda.md"
#define SONDA_CLOCK_FORMAT "%d-%m-%Y %H:%M:%S"

'''
    content = content[:includes_end] + constants + content[includes_end:]

# 3. Fix sonda_emit - remove sonda_report references
# The embedded version has sonda_report_length and sonda_report[] for the 255-byte mirror
# In standalone, we don't need this mirror
content = content.replace(
    '''    if (sonda_report_length < 255) {
        size_t keep = length;

        if (keep > 255 - sonda_report_length)
            keep = 255 - sonda_report_length;
        memcpy(sonda_report + sonda_report_length, bytes, keep);
        sonda_report_length += keep;
        sonda_report[sonda_report_length] = '\\0';
    }''',
    ''
)

# 4. Remove the comment about sonda_report mirror
content = content.replace(
    '''/* Escreve no relatorio e guarda os primeiros 255 bytes no espelho em memoria
 * (sonda_report), o excerto que o console volta a mostrar depois de LIMPAR. */''',
    '''/* Escreve no relatorio */''')

# 5. Replace sonda_publish with standalone version
pub_start = content.find('static void sonda_publish(')
if pub_start != -1:
    pub_end = content.find('static void ', pub_start + 1)
    if pub_end == -1:
        pub_end = content.find('int main', pub_start)
    if pub_end == -1:
        pub_end = len(content)
    standalone_pub = '''static void sonda_publish(unsigned long total)
{
    char excerpt[SONDA_CONSOLE_EXCERPT + 1];
    FILE *report;
    size_t bytes;

    report = fopen(SONDA_CLIPBOARD_PATH, "r");
    bytes = report != NULL ? fread(excerpt, 1, SONDA_CONSOLE_EXCERPT, report) : 0;
    if (report != NULL)
        fclose(report);
    excerpt[bytes] = '\\0';
    if (bytes == SONDA_CONSOLE_EXCERPT) {
        char *cut = strrchr(excerpt, '\\n');
        if (cut != NULL)
            *cut = '\\0';
    }
    printf("\\n[sonda] leitura dos registos de /var/run:\\n");
    if (excerpt[0] != '\\0') {
        printf("%s", excerpt);
        if (excerpt[strlen(excerpt) - 1] != '\\n')
            printf("\\n");
    }
    printf("[sonda] relatorio completo (%lu bytes) em " SONDA_CLIPBOARD_PATH
        "; F11 no Eolita grava " SONDA_CLIPBOARD_NAME ".\\n", total);
}

'''
    content = content[:pub_start] + standalone_pub + content[pub_end:]

# 6. Add main() function
main_func = '''
int main(void)
{
    FILE *report;
    time_t now = time(NULL);
    unsigned long total;

    printf("\\n$ sonda (so leitura dos registos de /var/run)\\n");
    report = fopen(SONDA_CLIPBOARD_TMP, "w");
    if (report == NULL) {
        fprintf(stderr, "sonda: nao foi possivel escrever %s (errno %d: %s).\\n",
            SONDA_CLIPBOARD_TMP, errno, strerror(errno));
        return 1;
    }
    sonda_room = SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE;
    sonda_write_report(report, now);
    if (fclose(report) != 0) {
        fprintf(stderr, "sonda: falha ao fechar %s (errno %d: %s).\\n",
            SONDA_CLIPBOARD_TMP, errno, strerror(errno));
        return 1;
    }
    if (rename(SONDA_CLIPBOARD_TMP, SONDA_CLIPBOARD_PATH) != 0) {
        fprintf(stderr, "sonda: falha ao renomear clipboard (errno %d: %s).\\n",
            errno, strerror(errno));
        return 1;
    }
    total = (unsigned long)((SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE) - sonda_room);
    sonda_publish(total);
    return 0;
}
'''

content = content + main_func

with open(path, 'w') as f:
    f.write(content)

print('sonda.c fixed for standalone')
print('New length:', len(content))
