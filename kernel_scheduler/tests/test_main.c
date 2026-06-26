#include <stdio.h>

int run_test_configuracion(void);
int run_test_peer_registry(void);
int run_test_conexiones(void);
int run_test_pcb_state(void);
int run_test_config_log(void);
int run_test_scheduler_admission(void);
int run_test_scheduler_fifo_dispatch(void);
int run_test_scheduler_rr(void);
int run_test_scheduler_cmn(void);
int run_test_scheduler_compactacion(void);
int run_test_scheduler_suspension(void);
int run_test_syscalls(void);
int run_test_io_scheduler(void);
int run_test_mutex_table(void);
int run_test_mutex_priority_inheritance(void);
int run_test_cleanup_finalization(void);
int run_test_peer_loop_routing(void);
int run_test_memory_contract(void);

int main(void)
{
    int failures = 0;

    failures += run_test_configuracion();
    failures += run_test_config_log();
    failures += run_test_pcb_state();
    failures += run_test_scheduler_admission();
    failures += run_test_scheduler_fifo_dispatch();
    failures += run_test_scheduler_rr();
    failures += run_test_scheduler_cmn();
    failures += run_test_scheduler_compactacion();
    failures += run_test_scheduler_suspension();
    failures += run_test_syscalls();
    failures += run_test_io_scheduler();
    failures += run_test_mutex_table();
    failures += run_test_mutex_priority_inheritance();
    failures += run_test_cleanup_finalization();
    failures += run_test_peer_loop_routing();
    failures += run_test_memory_contract();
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
