#include "control.h"
#include "isa.h"
#include <stdio.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
static bt_word word(int64_t v) { bt_word w; bt_word_set_value(&w,v); return w; }
static bool put(k3_vm *vm, unsigned offset, int64_t value)
{ bt_word w = word(value); return k3_vm_write(vm,K3_CONTROL_BASE + offset,&w); }
static int64_t get(k3_vm *vm, unsigned offset)
{ bt_word w = word(0); CHECK(k3_vm_read(vm,K3_CONTROL_BASE+offset,K3_MEM_R,&w)); return bt_word_value(&w); }
static bt_word op(unsigned opcode, unsigned a, unsigned b, int imm)
{
    bt_word w = word(0); unsigned vals[]={opcode,a,b}, pos[]={0,4,6}, widths[]={4,2,2};
    for (unsigned j=0;j<3;++j) for(unsigned i=0;i<widths[j];++i) {
        w.t[pos[j]+i]=(trit_t)((int)(vals[j]%3)-1); vals[j]/=3;
    }
    CHECK(bt_from_i64(imm,w.t+10,17)); return w;
}
static void translate_ram(void)
{
    k3_vm vm;
    k3_vm_init(&vm, NULL);
    CHECK(k3_vm_enable_control(&vm, K3_CONTROL_BASE));
    CHECK(k3_vm_create_space(&vm, 7));
    k3_addr va = UINT64_C(10460353203), pa = K3_ADDRESS_SPACE_WORDS - K3_PAGE_WORDS;
    CHECK(k3_vm_map_page(&vm, 7, va, pa, K3_MEM_R | K3_MEM_USER));
    CHECK(k3_vm_map_page(&vm, 7, va + 729, 7290, K3_MEM_R | K3_MEM_W));
    CHECK(k3_vm_map_page(&vm, 7, 19683, K3_CONTROL_BASE, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    CHECK(k3_vm_add_device(&vm, 6000, 130, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    CHECK(k3_vm_map_page(&vm, 7, 21870, 5832, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    size_t bytes = vm.memory.bytes, frames = vm.memory.frame_count;
    CHECK(k3_vm_set_memory_limit(&vm, bytes));
    vm.fault = (k3_page_fault){.address=999, .physical=888, .asid=44,
        .access=K3_MEM_X, .user=true, .cause=K3_FAULT_PERMISSION};
    vm.trap_context_valid=true; vm.saved_pc=va; vm.saved_asid=7; vm.saved_mode=K3_MODE_USER;
    CHECK(put(&vm,K3_CTL_ASID,7));
    CHECK(put(&vm,K3_CTL_VA,(int64_t)(va+728)));
    CHECK(put(&vm,K3_CTL_PA,123));
    unsigned access[]={K3_MEM_R|K3_MEM_USER, K3_MEM_W|K3_MEM_USER,
        K3_MEM_R|K3_MEM_W|K3_MEM_USER, K3_MEM_X|K3_MEM_USER, 0, K3_MEM_USER};
    for (size_t i=0;i<sizeof(access)/sizeof(access[0]);++i) {
        CHECK(put(&vm,K3_CTL_FLAGS,access[i]));
        CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_TRANSLATE_RAM));
        CHECK(get(&vm,K3_CTL_STATUS)==(i==0?0:-1));
        CHECK(get(&vm,K3_CTL_PA)==-1);
    }
    CHECK(put(&vm,K3_CTL_VA,(int64_t)(va+729)));
    CHECK(put(&vm,K3_CTL_FLAGS,K3_MEM_R|K3_MEM_USER));
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_TRANSLATE_RAM)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(put(&vm,K3_CTL_FLAGS,K3_MEM_R|K3_MEM_W));
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_TRANSLATE_RAM)); CHECK(get(&vm,K3_CTL_STATUS)==0);
    CHECK(get(&vm,K3_CTL_PA)==7290);
    /* Device aliases reject even when the mapping/device both permit USER. */
    k3_addr aliases[]={19683, 21870+168};
    for (size_t i=0;i<2;++i) {
        CHECK(put(&vm,K3_CTL_VA,(int64_t)aliases[i]));
        CHECK(put(&vm,K3_CTL_FLAGS,K3_MEM_R|K3_MEM_USER));
        CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_TRANSLATE_RAM));
        CHECK(get(&vm,K3_CTL_STATUS)==-1 && get(&vm,K3_CTL_PA)==7290);
    }
    CHECK(put(&vm,K3_CTL_VA,(int64_t)(va+1458)));
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_TRANSLATE_RAM)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(put(&vm,K3_CTL_ASID,8));
    CHECK(put(&vm,K3_CTL_VA,(int64_t)va));
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_TRANSLATE_RAM)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(put(&vm,K3_CTL_ASID,7));
    vm.user_base=0; vm.user_limit=va-1;
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_TRANSLATE_RAM)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(vm.asid==0 && vm.mode==K3_MODE_KERNEL && vm.saved_asid==7 && vm.saved_pc==va);
    CHECK(vm.trap_context_valid && vm.saved_mode==K3_MODE_USER);
    CHECK(vm.fault.address==999 && vm.fault.physical==888 && vm.fault.asid==44 &&
        vm.fault.access==K3_MEM_X && vm.fault.user && vm.fault.cause==K3_FAULT_PERMISSION);
    CHECK(vm.memory.bytes==bytes && vm.memory.frame_count==frames);
    k3_vm_destroy(&vm);
}

/* Keep the trap stack in ASID 0 while running user text/data in ASID 1. */
static void separate_address_space(void)
{
    k3_vm vm;
    bt_word out;
    k3_vm_init(&vm, NULL);
    CHECK(k3_vm_enable_control(&vm, K3_CONTROL_BASE));
    bt_word handler[] = {op(K3_OP_ADDI, 7, 0, -1), op(K3_OP_STORE, 0, 7, 0),
        op(K3_OP_LOAD, 0, 7, 0), op(K3_OP_ADDI, 7, 0, 1), op(K3_OP_ERET, 0, 0, 0)};
    bt_word user[] = {op(K3_OP_TRAP, 0, 0, 7), op(K3_OP_NOP, 0, 0, 0)};
    CHECK(k3_vm_load(&vm, handler, 5, 50));
    CHECK(k3_vm_load(&vm, user, 2, 7374));
    CHECK(k3_vm_protect_page(&vm, 0, 0, K3_MEM_R | K3_MEM_X));
    CHECK(k3_vm_protect_page(&vm, 0, 1458, K3_MEM_R | K3_MEM_W));
    k3_vm_set_trap_vector(&vm, 50);
    CHECK(put(&vm, K3_CTL_KERNEL_STACK, 2187));
    CHECK(put(&vm, K3_CTL_ASID, 1));
    CHECK(put(&vm, K3_CTL_COMMAND, K3_CTL_CREATE));
    CHECK(get(&vm, K3_CTL_STATUS) == 0);
    CHECK(k3_vm_map_page(&vm, 1, 0, 0, K3_MEM_R | K3_MEM_X));
    CHECK(k3_vm_map_page(&vm, 1, 2916, 7290, K3_MEM_R | K3_MEM_X | K3_MEM_USER));
    CHECK(k3_vm_map_page(&vm, 1, 4374, 8748, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    CHECK(k3_vm_map_page(&vm, 1, K3_CONTROL_BASE, K3_CONTROL_BASE, K3_MEM_R | K3_MEM_W));
    CHECK(k3_vm_create_space(&vm, 2));
    bt_word second[] = {op(K3_OP_NOP, 0, 0, 0), op(K3_OP_LDI, 0, 0, 99)};
    CHECK(k3_vm_load(&vm, second, 2, 9561));
    CHECK(k3_vm_map_page(&vm, 2, 2916, 9477, K3_MEM_R | K3_MEM_X | K3_MEM_USER));
    CHECK(k3_vm_map_page(&vm, 2, 4374, 10206, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    CHECK(put(&vm, K3_CTL_COMMAND, K3_CTL_SWITCH));
    CHECK(vm.asid == 1 && get(&vm, K3_CTL_STATUS) == 0);
    CHECK(put(&vm, K3_CTL_USER_ENTRY, 3000));
    CHECK(put(&vm, K3_CTL_USER_STACK, 5000));
    CHECK(put(&vm, K3_CTL_COMMAND, K3_CTL_ENTER_USER));
    CHECK(vm.mode == K3_MODE_USER && vm.pc == 3000);
    CHECK(!k3_vm_read(&vm, 0, K3_MEM_X, &out));
    CHECK(!k3_vm_read(&vm, 2186, K3_MEM_R, &out));
    vm.regs[7] = word(INT64_C(4294967296));
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.mode == K3_MODE_KERNEL && vm.asid == 0 && vm.pc == 50);
    CHECK(vm.saved_asid == 1 && vm.saved_pc == 3001);
    CHECK(get(&vm, K3_CTL_TRAP_VALID) == 1);
    CHECK(get(&vm, K3_CTL_SAVED_ASID) == 1);
    CHECK(get(&vm, K3_CTL_ACTIVE_IRQ) == -1);
    CHECK(get(&vm, K3_CTL_SAVED_SP) == INT64_C(4294967296));
    CHECK(bt_word_value(&vm.regs[7]) == 2187);
    CHECK(k3_vm_run(&vm, 5, NULL) == K3_VM_RUNNING);
    CHECK(vm.asid == 1 && vm.mode == K3_MODE_USER && vm.pc == 3001);
    CHECK(bt_word_value(&vm.regs[7]) == INT64_C(4294967296));
    /* IRQ delivery executes the first handler instruction in this step. */
    k3_vm_raise_irq(&vm, 3);
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.asid == 0 && vm.mode == K3_MODE_KERNEL && vm.pc == 51);
    CHECK(vm.saved_pc == 3001 && vm.saved_asid == 1);
    CHECK(get(&vm, K3_CTL_TRAP_REASON) == K3_TRAP_INTERRUPT);
    CHECK(get(&vm, K3_CTL_TRAP_CODE) == 3);
    CHECK(get(&vm, K3_CTL_ACTIVE_IRQ) == 3);
    CHECK(get(&vm, K3_CTL_PENDING_IRQS) == 0);
    CHECK(bt_word_value(&vm.regs[7]) == 2186);
    /* A guest scheduler may select an existing process as the return context. */
    CHECK(put(&vm, K3_CTL_SAVED_ASID, 99));
    CHECK(get(&vm, K3_CTL_STATUS) == -1 && vm.saved_asid == 1);
    CHECK(put(&vm, K3_CTL_SAVED_ASID, UINT32_MAX));
    CHECK(get(&vm, K3_CTL_STATUS) == -1 && vm.saved_asid == 1);
    CHECK(put(&vm, K3_CTL_SAVED_ASID, 2));
    CHECK(get(&vm, K3_CTL_STATUS) == 0 && vm.saved_asid == 2);
    CHECK(!k3_vm_drop_space(&vm, 2));
    CHECK(put(&vm, K3_CTL_SAVED_SP, 5000));
    CHECK(k3_vm_run(&vm, 4, NULL) == K3_VM_RUNNING);
    CHECK(vm.asid == 2 && vm.mode == K3_MODE_USER && vm.pc == 3001);
    CHECK(vm.active_irq == -1 && !vm.trap_context_valid && vm.irq_enabled);
    CHECK(bt_word_value(&vm.regs[7]) == 5000);
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.pc == 3002 && bt_word_value(&vm.regs[0]) == 99);
    k3_vm_set_mode(&vm, K3_MODE_KERNEL);
    CHECK(k3_vm_switch_space(&vm, 0));
    CHECK(put(&vm, K3_CTL_SAVED_ASID, 1));
    CHECK(get(&vm, K3_CTL_STATUS) == -1 && vm.saved_asid == 2);
    k3_vm_destroy(&vm);
}
int main(void)
{
    k3_vm vm; k3_vm_init(&vm,NULL);
    size_t initial=vm.memory.bytes;
    CHECK(k3_vm_set_memory_limit(&vm,initial));
    CHECK(!k3_vm_enable_control(&vm,K3_CONTROL_BASE));
    CHECK(vm.memory.bytes==initial && !vm.control.enabled);
    CHECK(k3_vm_set_memory_limit(&vm,K3_MEMORY_DEFAULT_LIMIT));
    CHECK(k3_vm_enable_control(&vm,K3_CONTROL_BASE));
    CHECK(!k3_vm_enable_control(&vm,K3_CONTROL_BASE));
    CHECK(vm.memory.frame_count==0);
    const k3_addr high=UINT64_C(4294967296)/K3_PAGE_WORDS*K3_PAGE_WORDS;
    CHECK(put(&vm,K3_CTL_VA,(int64_t)high)); CHECK(put(&vm,K3_CTL_PA,(int64_t)high));
    CHECK(put(&vm,K3_CTL_FLAGS,K3_MEM_RWX|K3_MEM_USER));
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_MAP)); CHECK(get(&vm,K3_CTL_STATUS)==0);
    bt_word value=word(42),out;
    CHECK(k3_vm_set_mem(&vm,high,&value));
    CHECK(k3_vm_get_mem(&vm,high,&out) && bt_word_value(&out)==42);
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_MAP)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(k3_vm_get_mem(&vm,high,&out) && bt_word_value(&out)==42);
    CHECK(put(&vm,K3_CTL_FLAGS,K3_MEM_R|K3_MEM_USER));
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_PROTECT)); CHECK(get(&vm,K3_CTL_STATUS)==0);
    CHECK(!k3_vm_set_mem(&vm,high,&value));
    CHECK(get(&vm,K3_CTL_FAULT_ADDR)==(int64_t)high);
    CHECK(get(&vm,K3_CTL_FAULT_ACCESS)==K3_MEM_W);
    CHECK(get(&vm,K3_CTL_FAULT_CAUSE)==K3_FAULT_PERMISSION);
    CHECK(get(&vm,K3_CTL_FAULT_ADDR_VALID)==1);
    CHECK(put(&vm,K3_CTL_ASID,3)); CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_CREATE));
    CHECK(get(&vm,K3_CTL_STATUS)==0);
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_SWITCH)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(vm.asid==0); /* Destination lacks executable next PC. */
    CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_DROP)); CHECK(get(&vm,K3_CTL_STATUS)==0);
    CHECK(put(&vm,K3_CTL_SAVED_PC,9)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(put(&vm,K3_CTL_ASID,0)); CHECK(put(&vm,K3_CTL_COMMAND,K3_CTL_UNMAP));
    CHECK(get(&vm,K3_CTL_STATUS)==0 && vm.memory.frame_count==0);

    /* A user-accessible alias cannot bypass physical control-device privileges. */
    CHECK(k3_vm_map_page(&vm,0,high,K3_CONTROL_BASE,K3_MEM_R|K3_MEM_W|K3_MEM_USER));
    k3_vm_set_mode(&vm,K3_MODE_USER);
    CHECK(!k3_vm_read(&vm,high,K3_MEM_R,&out));
    CHECK(vm.fault.cause==K3_FAULT_DEVICE);
    CHECK(!k3_vm_write(&vm,high,&value));
    k3_vm_set_mode(&vm,K3_MODE_KERNEL);
    CHECK(k3_vm_unmap_page(&vm,0,high));

    /* A guest STORE command enters user mode; TRAP returns to a real ERET handler. */
    bt_word program[]={op(K3_OP_LI,1,0,0),word(K3_CONTROL_BASE),
        op(K3_OP_LDI,0,0,K3_CTL_ENTER_USER),op(K3_OP_STORE,0,1,0),op(K3_OP_HALT,0,0,0)};
    bt_word user[]={op(K3_OP_TRAP,0,0,7),op(K3_OP_NOP,0,0,0)};
    bt_word handler[]={op(K3_OP_ADDI,7,0,-1),op(K3_OP_STORE,0,7,0),
        op(K3_OP_LOAD,0,7,0),op(K3_OP_ADDI,7,0,1),op(K3_OP_ERET,0,0,0)};
    CHECK(k3_vm_load(&vm,program,5,0)); CHECK(k3_vm_load(&vm,user,2,3000));
    CHECK(k3_vm_load(&vm,handler,5,50)); k3_vm_set_trap_vector(&vm,50);
    CHECK(k3_vm_protect_page(&vm,0,1458,K3_MEM_R|K3_MEM_W));
    CHECK(k3_vm_protect_page(&vm,0,0,K3_MEM_R|K3_MEM_X));
    CHECK(put(&vm,K3_CTL_KERNEL_STACK,2187));
    CHECK(get(&vm,K3_CTL_STACK_ENABLE)==1);
    CHECK(put(&vm,K3_CTL_USER_ENTRY,3000)); CHECK(put(&vm,K3_CTL_USER_STACK,5000));
    CHECK(k3_vm_step(&vm)==K3_VM_RUNNING); CHECK(k3_vm_step(&vm)==K3_VM_RUNNING);
    CHECK(k3_vm_step(&vm)==K3_VM_RUNNING);
    CHECK(vm.mode==K3_MODE_USER && vm.pc==3000 && bt_word_value(&vm.regs[7])==5000);
    CHECK(!k3_vm_read(&vm,K3_CONTROL_BASE,K3_MEM_R,&out));
    CHECK(!put(&vm,K3_CTL_COMMAND,K3_CTL_MAP));
    CHECK(k3_vm_step(&vm)==K3_VM_RUNNING);
    CHECK(vm.mode==K3_MODE_KERNEL && vm.pc==50 && vm.saved_pc==3001);
    CHECK(get(&vm,K3_CTL_TRAP_CODE)==7 && get(&vm,K3_CTL_SAVED_MODE)==K3_MODE_USER);
    CHECK(bt_word_value(&vm.regs[7])==2187);
    CHECK(get(&vm,K3_CTL_SAVED_SP)==5000);
    CHECK(put(&vm,K3_CTL_SAVED_PC,3002)); CHECK(get(&vm,K3_CTL_STATUS)==0);
    CHECK(k3_vm_run(&vm,5,NULL)==K3_VM_RUNNING);
    CHECK(vm.mode==K3_MODE_USER && vm.pc==3002 && !vm.trap_context_valid);
    CHECK(bt_word_value(&vm.regs[7])==5000);
    CHECK(!k3_vm_get_mem(&vm,2186,&out));
    k3_vm_reset(&vm); k3_vm_set_trap_vector(&vm,50);
    CHECK(k3_vm_run(&vm,3,NULL)==K3_VM_RUNNING && vm.mode==K3_MODE_USER);
    vm.regs[7]=word(INT64_C(4294967296)); /* Malicious/unmapped user stack. */
    CHECK(k3_vm_step(&vm)==K3_VM_RUNNING && vm.mode==K3_MODE_KERNEL);
    CHECK(bt_word_value(&vm.regs[7])==2187);
    CHECK(get(&vm,K3_CTL_SAVED_SP)==INT64_C(4294967296));
    CHECK(put(&vm,K3_CTL_SAVED_SP,5000));
    CHECK(k3_vm_run(&vm,5,NULL)==K3_VM_RUNNING && vm.mode==K3_MODE_USER);
    CHECK(bt_word_value(&vm.regs[7])==5000);
    k3_vm_set_mode(&vm,K3_MODE_KERNEL);
    CHECK(put(&vm,K3_CTL_FLAGS,128)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(put(&vm,K3_CTL_ASID,UINT32_MAX)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    CHECK(put(&vm,K3_CTL_COMMAND,999)); CHECK(get(&vm,K3_CTL_STATUS)==-1);
    k3_vm_destroy(&vm);
    separate_address_space();
    translate_ram();
    printf("test_control: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
