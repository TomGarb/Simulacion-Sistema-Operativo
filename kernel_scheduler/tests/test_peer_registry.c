#include "peer_registry.h"

#include <assert.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void crear_socket_pair(int sockets[2])
{
    int result = socketpair(AF_UNIX, SOCK_STREAM, 0, sockets);
    assert(result == 0);
}

int run_test_peer_registry(void)
{
    t_peer_registry *registry = peer_registry_create();
    int cpu_a[2];
    int cpu_b[2];
    int io_pair[2];
    t_tipo_io_sched tipo = IO_UNKNOWN;

    crear_socket_pair(cpu_a);
    crear_socket_pair(cpu_b);
    crear_socket_pair(io_pair);

    t_cpu_peer *primer_cpu = peer_registry_add_cpu(registry, cpu_a[0]);
    t_cpu_peer *segundo_cpu = peer_registry_add_cpu(registry, cpu_b[0]);

    assert(primer_cpu != NULL);
    assert(segundo_cpu != NULL);
    assert(primer_cpu->cpu_runtime_id != segundo_cpu->cpu_runtime_id);
    assert(peer_registry_cpu_count(registry) == 2u);

    assert(peer_registry_parse_io_type_name("stdin", &tipo));
    assert(tipo == IO_STDIN);
    assert(!peer_registry_parse_io_type_name("printer", &tipo));
    assert(tipo == IO_UNKNOWN);

    t_io_peer *io = peer_registry_add_io(registry, io_pair[0], IO_UNKNOWN, "printer");
    assert(io != NULL);
    assert(strcmp(io->nombre, "printer") == 0);
    assert(peer_registry_io_count(registry, IO_UNKNOWN) == 1u);
    assert(peer_registry_total_io_count(registry) == 1u);

    assert(peer_registry_remove_cpu_by_fd(registry, cpu_a[0]));
    assert(peer_registry_cpu_count(registry) == 1u);
    assert(peer_registry_remove_io_by_fd(registry, io_pair[0]));
    assert(peer_registry_total_io_count(registry) == 0u);

    close(cpu_a[1]);
    close(cpu_b[1]);
    close(io_pair[1]);
    peer_registry_destroy(registry);
    return 0;
}
