#include <stdio.h>

int run_test_configuracion(void);
int run_test_peer_registry(void);
int run_test_conexiones(void);

int main(void)
{
    int failures = 0;

    failures += run_test_configuracion();
    failures += run_test_peer_registry();
    failures += run_test_conexiones();

    if (failures == 0)
    {
        printf("kernel_scheduler tests: OK\n");
        return 0;
    }

    printf("kernel_scheduler tests: %d failure(s)\n", failures);
    return 1;
}
