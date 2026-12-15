#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/utils/getline.h"

int main(void)
{
    FILE *file = tmpfile();
    assert(file);
    fputs("\nabc\n", file);
    for (int i = 0; i < 20000; ++i)
        fputc('x', file);
    rewind(file);

    size_t size = 1;
    char *line = malloc(size);
    assert(line);
    assert(getline(&line, &size, file) == 1);
    assert(size >= 2 && !strcmp(line, "\n"));
    assert(getline(&line, &size, file) == 4);
    assert(size >= 5 && !strcmp(line, "abc\n"));
    assert(getline(&line, &size, file) == 20000);
    assert(size >= 20001 && strspn(line, "x") == 20000 && !line[20000]);
    assert(getline(&line, &size, file) == -1);
    free(line);
    fclose(file);
    return 0;
}
