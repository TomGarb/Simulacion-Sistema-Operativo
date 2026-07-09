#ifndef KERNEL_SCHEDULER_SCHEDULER_H_
#define KERNEL_SCHEDULER_SCHEDULER_H_

#include "pcb.h"
#include "peer_registry.h"
#include "conexion.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <commons/collections/list.h>
#include <pthread.h>
#include <semaphore.h>

typedef enum
{
    SCHED_MEM_CREAR_PROCESO = 0,
    SCHED_MEM_FINALIZAR_PROCESO,
    SCHED_MEM_ALLOC,
    SCHED_MEM_FREE,
    SCHED_MEM_READ,
    SCHED_MEM_WRITE,
    SCHED_MEM_SUSPENDER_PROCESO,
    SCHED_MEM_DESUSPENDER_PROCESO
} t_scheduler_mem_op;

typedef enum
{
    SCHED_MEM_RESULT_OK = 0,
    SCHED_MEM_RESULT_OUT_OF_MEMORY = 1,
    SCHED_MEM_RESULT_REQUIERE_COMPACTACION = 2,
    SCHED_MEM_RESULT_ERROR = 3,
    SCHED_MEM_RESULT_SEG_FAULT = 4
} t_scheduler_mem_result;

typedef bool (*t_scheduler_mem_sender)(t_scheduler_mem_op op, uint32_t pid, const char *path, void *ctx);
typedef bool (*t_scheduler_dispatch_sender)(int cpu_fd, t_op_code op, uint32_t pid, uint32_t dispatch_generation, void *ctx);
typedef bool (*t_scheduler_interrupt_sender)(int cpu_fd, t_op_code op, uint32_t pid, uint32_t motivo, void *ctx);
typedef void (*t_scheduler_log_sink)(const char *mensaje, void *ctx);

typedef struct t_mutex_table t_mutex_table;
typedef struct t_io_scheduler t_io_scheduler;

#define SCHED_INT_FIN_QUANTUM 0u
#define SCHED_INT_DESALOJO_PRIORIDAD 1u
#define SCHED_INT_COMPACTACION 2u

typedef enum
{
    SCHED_PLANIFICACION_FIFO = 0,
    SCHED_PLANIFICACION_RR,
    SCHED_PLANIFICACION_CMN
} t_scheduler_algoritmo;

typedef enum
{
    SCHED_COLA_FIFO = 0,
    SCHED_COLA_RR
} t_scheduler_algoritmo_cola;

typedef struct
{
    uint32_t pid_desalojado;
    int prioridad_desalojado;
    uint32_t pid_nuevo;
    int prioridad_nueva;
} t_scheduler_desalojo_prioridad;

typedef struct
{
    pthread_mutex_t mutex;
    sem_t sem_new;
    sem_t sem_ready;
    uint32_t siguiente_pid;
    t_list *pcbs;
    t_cola_pcb *cola_new;
    t_cola_pcb *cola_ready;
    t_cola_pcb *cola_block;
    t_cola_pcb *cola_susp_block;
    t_cola_pcb *cola_susp_ready;
    t_cola_pcb *cola_exit;
    t_scheduler_algoritmo algoritmo;
    t_scheduler_algoritmo_cola *algoritmos_cmn;
    size_t cantidad_colas_cmn;
    uint32_t quantum_ms;
    uint32_t suspension_timeout_ms;
    bool queue_preemption;
    bool compactacion_en_curso;
    t_list *compactacion_pendientes;
    t_list *memoria_pendientes;
    t_scheduler_mem_sender enviar_memoria;
    void *memoria_ctx;
    t_scheduler_log_sink log_sink;
    void *log_ctx;
} t_scheduler_state;

t_scheduler_state *scheduler_crear(t_scheduler_mem_sender enviar_memoria, void *memoria_ctx);
void scheduler_destruir(t_scheduler_state *scheduler);
void scheduler_set_log_sink(t_scheduler_state *scheduler, t_scheduler_log_sink sink, void *ctx);
bool scheduler_configurar_planificacion(t_scheduler_state *scheduler,
                                        t_scheduler_algoritmo algoritmo,
                                        const t_scheduler_algoritmo_cola *algoritmos_cmn,
                                        size_t cantidad_colas_cmn,
                                        uint32_t quantum_ms,
                                        bool queue_preemption);
bool scheduler_configurar_suspension(t_scheduler_state *scheduler, uint32_t timeout_ms);

t_pcb *scheduler_crear_proceso_inicial(t_scheduler_state *scheduler, const char *path, int prioridad);
t_pcb *scheduler_iniciar_proceso(t_scheduler_state *scheduler, const char *path, int prioridad);
t_pcb *scheduler_admitir_siguiente_new(t_scheduler_state *scheduler);
bool scheduler_finalizar_proceso(t_scheduler_state *scheduler, uint32_t pid, const char *motivo);
bool scheduler_enviar_memoria_mock(t_scheduler_state *scheduler, t_scheduler_mem_op op, uint32_t pid, const char *payload);
t_scheduler_mem_result scheduler_ultimo_resultado_memoria(void);
void scheduler_registrar_resultado_memoria(t_scheduler_mem_result resultado);
bool scheduler_finalizar_proceso_con_recursos(t_scheduler_state *scheduler,
                                              t_peer_registry *registry,
                                              t_mutex_table *mutex_table,
                                              t_io_scheduler *io_scheduler,
                                              uint32_t pid,
                                              const char *motivo,
                                              char **log_out);
bool scheduler_bloquear_proceso(t_scheduler_state *scheduler, uint32_t pid);
bool scheduler_bloquear_por_memoria(t_scheduler_state *scheduler,
                                    t_peer_registry *registry,
                                    uint32_t pid,
                                    uint32_t segmento,
                                    uint32_t tamanio);
bool scheduler_desbloquear_proceso(t_scheduler_state *scheduler, uint32_t pid);
bool scheduler_suspension_timeout_expirado(t_scheduler_state *scheduler, uint32_t pid, uint32_t bloqueo_generation);
size_t scheduler_reintentar_desuspender(t_scheduler_state *scheduler);
size_t scheduler_reintentar_memoria_pendiente(t_scheduler_state *scheduler,
                                              t_peer_registry *registry,
                                              t_mutex_table *mutex_table,
                                              t_io_scheduler *io_scheduler);
size_t scheduler_dispatch_fifo(t_scheduler_state *scheduler,
                               t_peer_registry *registry,
                               t_scheduler_dispatch_sender enviar_dispatch,
                               void *ctx);
size_t scheduler_dispatch_rr(t_scheduler_state *scheduler,
                             t_peer_registry *registry,
                             t_scheduler_dispatch_sender enviar_dispatch,
                             void *dispatch_ctx,
                             uint32_t quantum_ms,
                             t_scheduler_interrupt_sender enviar_interrupcion,
                             void *interrupcion_ctx);
size_t scheduler_dispatch_cmn(t_scheduler_state *scheduler,
                              t_peer_registry *registry,
                              t_scheduler_dispatch_sender enviar_dispatch,
                              void *dispatch_ctx,
                              t_scheduler_interrupt_sender enviar_interrupcion,
                              void *interrupcion_ctx);
bool scheduler_cmn_solicitar_desalojo_prioritario(t_scheduler_state *scheduler,
                                                  t_peer_registry *registry,
                                                  t_scheduler_interrupt_sender enviar_interrupcion,
                                                  void *ctx,
                                                  t_scheduler_desalojo_prioridad *desalojo_out);
bool scheduler_rr_quantum_expirado(t_scheduler_state *scheduler,
                                   uint32_t pid,
                                   uint32_t dispatch_generation,
                                   int cpu_fd,
                                   t_scheduler_interrupt_sender enviar_interrupcion,
                                   void *ctx);
bool scheduler_registrar_desalojo_quantum(t_scheduler_state *scheduler,
                                          t_peer_registry *registry,
                                          uint32_t pid,
                                          uint32_t dispatch_generation,
                                          char **log_out);
bool scheduler_registrar_desalojo_prioridad(t_scheduler_state *scheduler,
                                            t_peer_registry *registry,
                                            uint32_t pid,
                                            uint32_t dispatch_generation);
bool scheduler_compactacion_en_curso(t_scheduler_state *scheduler);
size_t scheduler_compactacion_solicitar_desalojos(t_scheduler_state *scheduler,
                                                  t_peer_registry *registry,
                                                  t_scheduler_interrupt_sender enviar_interrupcion,
                                                  void *ctx,
                                                  bool excluir_pid_actual,
                                                  uint32_t pid_actual);
bool scheduler_registrar_desalojo_compactacion(t_scheduler_state *scheduler,
                                               t_peer_registry *registry,
                                               uint32_t pid,
                                               uint32_t dispatch_generation,
                                               bool *compactacion_lista_out);
bool scheduler_compactacion_finalizar(t_scheduler_state *scheduler);
size_t scheduler_finalizar_todos_por_bsod(t_scheduler_state *scheduler, t_peer_registry *registry);
size_t scheduler_recalcular_prioridades_mutex(t_scheduler_state *scheduler, t_mutex_table *mutex_table);

t_pcb *scheduler_buscar_pcb(t_scheduler_state *scheduler, uint32_t pid);
uint32_t scheduler_siguiente_pid(t_scheduler_state *scheduler);
size_t scheduler_cantidad_new(t_scheduler_state *scheduler);
size_t scheduler_cantidad_ready(t_scheduler_state *scheduler);
size_t scheduler_cantidad_block(t_scheduler_state *scheduler);
size_t scheduler_cantidad_susp_block(t_scheduler_state *scheduler);
size_t scheduler_cantidad_susp_ready(t_scheduler_state *scheduler);
size_t scheduler_cantidad_exit(t_scheduler_state *scheduler);

#endif
