/* One-shot UNTIMED residual inventory. Standalone amalgam inclusion exposes
 * private counters without adding a probe or overhead to shipping code.
 * Build from repo root: cc -O2 -g -Isrc/include -Isrc/conf
 *   test/c/probe-g1c-residual.c -lm -lpthread -ldl -o tmp/residual-probe
 * Run with unchanged churn workload path as argv[1]. */
#include "../../test/c/g1c-allocation-tracker.h"
#include "instrumented-amalgam.c"
#include <malloc/malloc.h>
#include <assert.h>
static BENDER_THREAD_LOCAL size_t kinds[32], bytes[32], payload[32];
static BENDER_THREAD_LOCAL size_t channels, sup_channels, channel_queues, packed_count, packed_bytes;
static BENDER_THREAD_LOCAL size_t process_count, mailbox_count, mailbox_bytes, native_count, native_reserved;
static BENDER_THREAD_LOCAL size_t threaded_count, threaded_bytes, native_committed;
static BENDER_THREAD_LOCAL size_t detached_envs, detached_env_bytes, array_bytes, table_bytes, buffer_bytes;
static void probe_channel(BenderChannel *c) {
    channels++;
    fprintf(stderr,"QOWNER lane=%d channel=%p item_q=%p items=%p/%d reads=%p/%d writes=%p/%d\n",bender_vm.lane_id,(void*)c,(void*)&c->items,c->items.data,c->items.capacity,c->read_pending.data,c->read_pending.capacity,c->write_pending.data,c->write_pending.capacity);
    channel_queues += (size_t) c->items.capacity * sizeof(Bender);
    channel_queues += (size_t) (c->read_pending.capacity + c->write_pending.capacity) * sizeof(BenderChannelPending);
    if (bender_chan_needs_pack(c)) {
        int n = bender_q_count(&c->items);
        for (int i = 0; i < n; i++) {
            Bender x = ((Bender *) c->items.data)[(c->items.head + i) % c->items.capacity];
            if (bender_checktype(x, BENDER_BUFFER)) {
                BenderBuffer *b = bender_unwrap_buffer(x);
                packed_count++; packed_bytes += sizeof(*b) + b->capacity;
            }
        }
    }
}
static void probe_list(BenderGCObject *o) {
    for (; o; o = o->data.next) {
        unsigned k = bender_gc_type(o);
        if (k >= 32) abort();
        kinds[k]++;
        BenderSlabPage *page = bender_slab_page_for(o);
        size_t n = page ? bender_slab_classes[page->class_index] : malloc_size(o);
        bytes[k] += n;
        switch (k) {
            case BENDER_MEMORY_FIBER: {
                BenderFiber *f = (BenderFiber *) o;
                payload[k] += f->value_stack_page ? 0 : (size_t) f->capacity * sizeof(Bender);
                payload[k] += f->string_scratch_capacity;
                if (f->native_stack_base) { native_count++; native_reserved += f->native_stack_size; native_committed += f->native_stack_committed ? (size_t)((char *)f->native_stack_base + f->native_stack_size - (char *)f->native_stack_committed) : f->native_stack_size; }
                break;
            }
            case BENDER_MEMORY_ARRAY: case BENDER_MEMORY_ARRAY_WEAK:
                array_bytes += (size_t) ((BenderArray *) o)->capacity * sizeof(Bender); break;
            case BENDER_MEMORY_TABLE: case BENDER_MEMORY_TABLE_WEAKK:
            case BENDER_MEMORY_TABLE_WEAKV: case BENDER_MEMORY_TABLE_WEAKKV:
                table_bytes += (size_t) ((BenderTable *) o)->capacity * sizeof(BenderKV); break;
            case BENDER_MEMORY_BUFFER: buffer_bytes += ((BenderBuffer *) o)->capacity; break;
            case BENDER_MEMORY_FUNCENV: {
                BenderFuncEnv *e = (BenderFuncEnv *) o;
                if (!e->offset) { detached_envs++; detached_env_bytes += (size_t) e->length * sizeof(Bender); }
                break;
            }
            case BENDER_MEMORY_ABSTRACT: case BENDER_MEMORY_THREADED_ABSTRACT: {
                BenderAbstractHead *h = (BenderAbstractHead *) o;
                void *p = (void *) &h->data;
                if (h->type == &bender_channel_type) probe_channel(p);
                if (h->type == &bender_proc_type) {
                    BenderProcess *proc = p; process_count++;
                    if (proc->sup) sup_channels++;
                    if (proc->mailbox) {
                        BenderMailbox *m = proc->mailbox;
                        mailbox_count++; mailbox_bytes += sizeof(*m) + (size_t) m->cap * sizeof(BenderMailItem) + (size_t) m->wcap * sizeof(BenderMailWaiter);
                    }
                }
                break;
            }
            default: break;
        }
    }
}
static BENDER_THREAD_LOCAL int snapshot;
static Bender dump(int32_t argc, Bender *argv) {
    (void) argc; (void) argv;
    memset(kinds, 0, sizeof kinds); memset(bytes, 0, sizeof bytes); memset(payload, 0, sizeof payload);
    channels=sup_channels=channel_queues=packed_count=packed_bytes=process_count=mailbox_count=mailbox_bytes=native_count=native_reserved=0;
    threaded_count=threaded_bytes=native_committed=0;
    detached_envs=detached_env_bytes=array_bytes=table_bytes=buffer_bytes=0;
    BenderSlabState *ss = bender_vm.slab_state;
    probe_list(bender_vm.blocks); probe_list(bender_vm.string_blocks); probe_list(bender_vm.weak_blocks);
    for (int k = 0; k < 3; k++) { probe_list(bender_vm.sweep_pending[k]); probe_list(bender_vm.gc_quarantine[k]); }
    for (size_t i = 0; i < ss->fibers_count; i++)
        for (int k = 0; k < 3; k++) probe_list(ss->fibers[i]->heap_lists[k]);
    for (int32_t i = 0; i < bender_vm.threaded_abstracts.capacity; i++) {
        BenderKV kv = bender_vm.threaded_abstracts.data[i];
        if (!bender_checktype(kv.key, BENDER_ABSTRACT)) continue;
        BenderAbstractHead *h = bender_abstract_head(bender_unwrap_abstract(kv.key));
        if (!h->type) continue;
        threaded_count++; threaded_bytes += sizeof(*h) + h->size;
        if (h->type == &bender_channel_type) probe_channel(bender_unwrap_abstract(kv.key));
    }
    fprintf(stderr,"VECTORS lane=%d threaded_count=%zu threaded_object_bytes=%zu threaded_registry_count=%d threaded_registry_capacity=%d threaded_registry_bytes=%zu active_tasks_count=%d active_tasks_capacity=%d active_tasks_bytes=%zu fiber_census_capacity=%zu fiber_census_bytes=%zu xfb_capacity=%zu xfb_bytes=%zu native_committed=%zu\n",bender_vm.lane_id,threaded_count,threaded_bytes,bender_vm.threaded_abstracts.count,bender_vm.threaded_abstracts.capacity,(size_t)bender_vm.threaded_abstracts.capacity*sizeof(BenderKV),bender_vm.active_tasks.count,bender_vm.active_tasks.capacity,(size_t)bender_vm.active_tasks.capacity*sizeof(BenderKV),ss->fibers_cap,ss->fibers_cap*sizeof(BenderFiber *),ss->xfb_cap,ss->xfb_cap*sizeof(Bender),native_committed);
    size_t chunks=0, pid_bytes=0, freecap=0, fresh=0;
    for (int i = 0; i < BENDER_PID_SHARDS; i++) {
        BenderPidShard *sh = bender_pid_shards + i;
        pthread_mutex_lock(&sh->lock);
        fresh += sh->fresh; freecap += sh->capfree;
        for (int c = 0; c < BENDER_PID_NCHUNKS; c++) if (sh->chunks[c]) chunks++;
        pthread_mutex_unlock(&sh->lock);
    }
    pid_bytes = chunks * BENDER_PID_CHUNK * sizeof(BenderPidSlot);
    BenderGcArenaStats st; bender_gc_arena_stats(&st);
    malloc_statistics_t ms;
    malloc_zone_statistics(NULL, &ms);
    fprintf(stderr,"MALLOC lane=%d blocks=%u in_use=%zu allocated=%zu max_in_use=%zu\n",bender_vm.lane_id,ms.blocks_in_use,ms.size_in_use,ms.size_allocated,ms.max_size_in_use);

    fprintf(stderr, "RESIDUAL lane=%d snapshot=%d footprint=%zu pool_pages=%zu stack_slots=%zu arena_hw=%zu arena_trimmed=%zu pid_chunks=%zu pid_chunk_bytes=%zu pid_free_capacity=%zu pid_free_bytes=%zu pid_fresh=%zu lane_registry_count=%d lane_registry_capacity=%d lane_registry_bytes=%zu inbox_count=%d inbox_capacity=%d inbox_bytes=%zu c_registry_count=%zu c_registry_capacity=%zu c_registry_bytes=%zu spawn_capacity=%d spawn_bytes=%zu\n",
      bender_vm.lane_id, ++snapshot, st.os_resident, st.pool_pages, st.stack_slots, st.hw, st.trimmed_units*st.trim_unit,
      chunks,pid_bytes,freecap,freecap*sizeof(uint32_t),fresh,
      bender_lane_local?bender_lane_local->count:0,bender_lane_local?bender_lane_local->capacity:0,bender_lane_local?(size_t)bender_lane_local->capacity*sizeof(BenderKV):0,
      bender_inbox_nslots,bender_inbox_slots_cap,(size_t)bender_inbox_slots_cap*sizeof(BenderInboxSlot),
      bender_vm.registry_count,bender_vm.registry_cap,bender_vm.registry_cap*sizeof(BenderCFunRegistry),bender_vm.spawn.capacity,(size_t)bender_vm.spawn.capacity*sizeof(BenderTask));
    fprintf(stderr,"PAYLOAD lane=%d channels=%zu sup_refs=%zu channel_queue_bytes=%zu queued_marshal_count=%zu queued_marshal_bytes=%zu processes=%zu mailboxes=%zu mailbox_bytes=%zu native_stacks=%zu native_reserved=%zu malloc_stack_and_scratch=%zu detached_env_count=%zu detached_env_bytes=%zu array_bytes=%zu table_bytes=%zu gc_buffer_bytes=%zu\n",bender_vm.lane_id,channels,sup_channels,channel_queues,packed_count,packed_bytes,process_count,mailbox_count,mailbox_bytes,native_count,native_reserved,payload[BENDER_MEMORY_FIBER],detached_envs,detached_env_bytes,array_bytes,table_bytes,buffer_bytes);
    for (int k = 0; k < 32; k++) if (kinds[k]) fprintf(stderr,"KIND lane=%d type=%d count=%zu object_bytes=%zu\n",bender_vm.lane_id,k,kinds[k],bytes[k]);
    for (int i=1;i<5;i++) fprintf(stderr,"INIT lane=%d path=%d births=%zu dirty=%zu\n",bender_vm.lane_id,i,fin_births[i],fin_dirty[i]);
    fprintf(stderr,"RUNQ lane=%d ptr=%p bytes=%zu\n",bender_vm.lane_id,bender_vm.spawn.data,(size_t)bender_vm.spawn.capacity*sizeof(BenderTask));
    pthread_mutex_lock(&g1c_lock);
    for (int b=0;b<65536;b++) for(G1cAllocation *a=g1c_allocations[b];a;a=a->next) {
        G1cSite *s=&g1c_sites[a->site];
        if (s->line==353 && strstr(s->file,"ev.c")) fprintf(stderr,"QLIVE lane=%d ptr=%p bytes=%zu\n",bender_vm.lane_id,a->p,a->bytes);
    }
    pthread_mutex_unlock(&g1c_lock);
    g1c_dump();
    if (snapshot == 3) fin_trace_queue = 1;
    return bender_wrap_nil();
}
static const BenderReg regs[] = {{"residual-dump",dump,NULL},{NULL,NULL,NULL}};
int main(int argc, char **argv) {
    assert(argc == 2);
    assert(!bender_init());
    fprintf(stderr,"SIZES fiber=%zu proc=%zu abstract_head=%zu proc_total=%zu channel=%zu channel_total=%zu mailbox=%zu mailitem=%zu waiter=%zu pending=%zu pid_chunk=%zu\n",sizeof(BenderFiber),sizeof(BenderProcess),sizeof(BenderAbstractHead),sizeof(BenderAbstractHead)+sizeof(BenderProcess),sizeof(BenderChannel),sizeof(BenderAbstractHead)+sizeof(BenderChannel),sizeof(BenderMailbox),sizeof(BenderMailItem),sizeof(BenderMailWaiter),sizeof(BenderChannelPending),BENDER_PID_CHUNK*sizeof(BenderPidSlot));
    BenderTable *env=bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    bender_cfuns(env,NULL,regs);
    FILE *f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
    char *code=malloc((size_t)n+1);assert(code);assert(fread(code,1,(size_t)n,f)==(size_t)n);code[n]=0;fclose(f);
    int status=bender_dostring(env,code,argv[1],NULL);
    free(code);bender_deinit();
    size_t live=0, bytes=0;
    pthread_mutex_lock(&g1c_lock);
    for(int i=0;i<g1c_nsites;i++) if(g1c_sites[i].line==353 && strstr(g1c_sites[i].file,"ev.c")) { live+=g1c_sites[i].live;bytes+=g1c_sites[i].bytes; }
    pthread_mutex_unlock(&g1c_lock);
    fprintf(stderr,"AFTER_DEINIT queue_live=%zu bytes=%zu\n",live,bytes);
    return status;
}
