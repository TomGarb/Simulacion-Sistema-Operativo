#include <stdio.h>

int run_test_estructuras(void);
int run_test_config_utils(void);

int main(void)
{
    int failures = 0;

    failures += run_test_estructuras();
    failures += run_test_config_utils();

    if (failures == 0)
    {
        printf("utils tests: OK\n");
        return 0;
    }

    printf("utils tests: %d failure(s)\n", failures);
    return 1;
}
