#ifndef SYSTEM_IF_H
#define SYSTEM_IF_H

/* System dependent, arch/board independent */
void cpldupd_delay(unsigned long microseconds);
void cpldupd_printx(const char *fmt, ...);
void *cpldupd_malloc(unsigned int size);
void cpldupd_free(void *ptr);
void cpldupd_show_progress(unsigned int current_clk,
                           unsigned int target_clk,
                           unsigned long minisecond);

int alloc_filedata(char *filename, char **file_data);
void free_filedata(char *file_data);

#endif
