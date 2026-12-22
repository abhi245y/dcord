// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../src/core/protocol.hpp"
#include "../src/core/hook.hpp"
#include "../src/core/shellui_lock.hpp"
#include <cassert>
#include <cstdlib>
#include <initializer_list>
int overlay_abort_requested=0;
using namespace overlay;
static void* mapped=nullptr;static std::size_t mapped_size=0;static int reported_prot=PROT_READ|PROT_EXEC;
static bool deny_restore=false;static int restore_prot=0;
static int mapped_prot=0;static bool deny_write=false,deny_trampoline=false;
static int query(void* at,void** lo,void** hi,int* prot){
    if(at!=mapped)return -1;*lo=mapped;*hi=static_cast<char*>(mapped)+mapped_size;*prot=reported_prot;return 0;
}
static Hook active;static int observed=0;
static void replacement(int* n){reinterpret_cast<void(*)(int*)>(active.trampoline)(n);++observed;}
static void* host_mmap(void* at,std::size_t n,int p,int f,int fd,long off){return mmap(at,n,p,f,fd,off);}
static int host_munmap(void* at,std::size_t n){return munmap(at,n);}
static int host_mprotect(void* at,std::size_t n,int prot){
    if(deny_restore&&at==mapped&&prot==restore_prot)return -1;
    if((deny_write&&at==mapped&&(prot&PROT_WRITE))||
       (deny_trampoline&&at!=mapped&&(prot&PROT_EXEC)))return -1;
    int rc=mprotect(at,n,prot);if(!rc&&at==mapped)mapped_prot=prot;return rc;
}
static int refused_query(void*,void**,void**,int*){return -1;}
static void check_jump(const std::uint8_t* code,const void* to){
    assert(code[0]==0x48&&code[1]==0xb8&&code[10]==0xff&&code[11]==0xe0);
    std::uintptr_t address=0;std::memcpy(&address,code+2,8);assert(address==reinterpret_cast<std::uintptr_t>(to));
}
static void check_preserving_jump(const std::uint8_t* code,const void* to){
    assert(code[0]==0xff&&code[1]==0x25);
    for(int i=2;i<6;i++)assert(!code[i]);
    std::uintptr_t address=0;std::memcpy(&address,code+6,8);assert(address==reinterpret_cast<std::uintptr_t>(to));
}
// With a pool and RWX target pages, hooks must not call any of these.
static int no_mprotect(void*,std::size_t,int){assert(!"mprotect called");return -1;}
static void* no_mmap(void*,std::size_t,int,int,int,long){assert(!"mmap called");return nullptr;}
static int no_munmap(void*,std::size_t){assert(!"munmap called");return -1;}
static bool ours_live=false;
static void counted_replacement(int* n){
    reinterpret_cast<void(*)(int*)>(active.trampoline)(n);
    if(ours_live)*n+=256;
}
static int call_target(){int n=0;reinterpret_cast<void(*)(int*)>(mapped)(&n);return n;}
// Pool slots, chaining over another overlay's detour and teardown below a later one. Each layer
// adds its own amount: original 1, the overlay below us 16, ours 256, the overlay on top 4096.
static void test_pool_and_chaining(){
    const auto page=std::size_t(sysconf(_SC_PAGESIZE));
    auto* code=static_cast<std::uint8_t*>(mmap(nullptr,2*page,prot_rwx,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
    assert(code!=MAP_FAILED);
    mapped=code;mapped_size=page;reported_prot=prot_rwx;
    std::uint8_t* below=code+0x400,*below_trampoline=code+0x500,*top=code+0x600,*slots=code+page;
    // push rbp; mov rbp,rsp; nop; add dword [rdi],1; nops; pop rbp; ret
    std::uint8_t function[18];std::memset(function,0x90,sizeof function);
    const std::uint8_t head[]={0x55,0x48,0x89,0xe5,0x90,0x83,0x07,0x01};
    std::memcpy(function,head,sizeof head);function[16]=0x5d;function[17]=0xc3;
    const std::uint8_t add_16[]={0x83,0x07,0x10},add_4096[]={0x81,0x07,0x00,0x10,0x00,0x00};
    std::memcpy(top,add_4096,sizeof add_4096);
    preserving_jump(top+sizeof add_4096,reinterpret_cast<void*>(&counted_replacement));
    TrampolinePool pool(reinterpret_cast<std::uintptr_t>(slots),page);assert(pool.provided());
    for(std::size_t detour:{0,5,12,14})for(bool stacked:{false,true}){
        std::memcpy(code,function,sizeof function);
        if(detour){
            // The other overlay moved exactly the bytes it overwrote and returns right after them.
            std::memcpy(below,add_16,sizeof add_16);preserving_jump(below+sizeof add_16,below_trampoline);
            std::memcpy(below_trampoline,function,detour);preserving_jump(below_trampoline+detour,code+detour);
            if(detour==5)assert(near_jump(code,code,below));
            else if(detour==12)absolute_jump(code,below);
            else preserving_jump(code,below);
        }
        const int prior=detour?17:1;assert(call_target()==prior);
        std::uint8_t entry[16];std::memcpy(entry,code,16);
        active=Hook{};ours_live=true;
        assert(prepare_hook(active,code,reinterpret_cast<void*>(&counted_replacement),query,no_mprotect,no_mmap,no_munmap,nullptr,&pool));
        const auto slot=reinterpret_cast<std::uintptr_t>(active.trampoline);
        assert(active.pooled&&active.chained==detour&&!(slot&63));
        assert(slot>=reinterpret_cast<std::uintptr_t>(slots)&&slot+trampoline_slot<=reinterpret_cast<std::uintptr_t>(slots)+page);
        assert(install_hook(active,query)&&call_target()==prior+256);
        // Bytes the overlay below may return to are untouched.
        if(detour)assert(!std::memcmp(code+(detour==5?5:12),entry+(detour==5?5:12),detour==5?11:4));
        ours_live=false; // as drain_callbacks does before removal
        if(!stacked){
            assert(remove_hook(active,query)&&!active.installed&&!active.passthrough);
            assert(!std::memcmp(code,entry,16)&&call_target()==prior);
            continue;
        }
        if(detour==5)assert(near_jump(code,code,top)); // the one below still returns to code+5
        else absolute_jump(code,top);
        std::memcpy(entry,code,16);
        assert(remove_hook(active,query)&&!active.installed&&active.passthrough&&active.was_installed);
        assert(!std::memcmp(code,entry,16)); // the overlay on top keeps its hook
        discard_uninstalled_hook(active,no_munmap);assert(active.trampoline);
        assert(call_target()==prior+4096); // everyone but us still runs
    }
    // Prepared but never installed: the slot is dropped, not unmapped. An exhausted pool refuses.
    std::memcpy(code,function,sizeof function);
    TrampolinePool one(reinterpret_cast<std::uintptr_t>(slots),trampoline_slot);
    Hook first,second;
    assert(prepare_hook(first,code,reinterpret_cast<void*>(&counted_replacement),query,no_mprotect,no_mmap,no_munmap,nullptr,&one));
    discard_uninstalled_hook(first,no_munmap);assert(!first.trampoline&&!first.target);
    assert(!prepare_hook(second,code,reinterpret_cast<void*>(&counted_replacement),query,no_mprotect,no_mmap,no_munmap,nullptr,&one));
    // An empty pool falls back to our own mapping, for a 5-byte detour within its reach.
    TrampolinePool none(0,0);assert(!none.provided());
    assert(near_jump(code,code,below));
    assert(prepare_hook(second,code,reinterpret_cast<void*>(&counted_replacement),query,host_mprotect,host_mmap,host_munmap,nullptr,&none));
    assert(!second.pooled&&second.chained==5);discard_uninstalled_hook(second,host_munmap);
    // Refused: a detour to itself or to our replacement (both would loop), or one out of range.
    absolute_jump(code,code);Hook loop;
    assert(!prepare_hook(loop,code,reinterpret_cast<void*>(&counted_replacement),query,no_mprotect,no_mmap,no_munmap,nullptr,&pool));
    absolute_jump(code,reinterpret_cast<void*>(&counted_replacement));
    assert(!prepare_hook(loop,code,reinterpret_cast<void*>(&counted_replacement),query,no_mprotect,no_mmap,no_munmap,nullptr,&pool));
    std::uint8_t jump[5];
    assert(!near_jump(jump,reinterpret_cast<void*>(std::uintptr_t(0x10000)),reinterpret_cast<void*>(std::uintptr_t(0x200000000))));
    std::uintptr_t to=0;const std::uint8_t null_jump[16]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    assert(!home_bridge::decode_detour(null_jump,0x20000,&to));
    const std::uint8_t back[16]={0xe9,0xfb,0xff,0xfe,0xff}; // rel32 = -0x10005
    assert(home_bridge::decode_detour(back,0x30000,&to)==5&&to==0x20000);
    munmap(code,2*page);active=Hook{};
}
static void test_shellui_lock(){
    using Result=ShelluiLock::Result;
    char directory[]="/tmp/overlay-lock-test-XXXXXX";assert(mkdtemp(directory));
    {ShelluiLock first(0,directory);assert(first.result==Result::held);
     ShelluiLock second(40,directory);assert(second.result==Result::timed_out);
     first.release();
     ShelluiLock third(0,directory);assert(third.result==Result::held);}
    ShelluiLock missing(1000,"/nonexistent/shellui-coord");assert(missing.result==Result::unavailable);
    char file[256];assert(path(file,sizeof file,directory,"pt.lock"));
    assert(!std::remove(file)&&!rmdir(directory));
}
int main(){
    test_shellui_lock();
    test_pool_and_chaining();
    Request r;r.pid=123;r.epoch=456;r.build=789;r.token=1;r.deadline_ms=15000;
    for(auto& f:r.functions)f=0x100000;
    assert(valid(r,123,789,456,10000));
    assert(!valid(r,123,789,457,10000)); // independent startup epoch rejects the unchanged request
    auto bad=r;bad.pid=124;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.build++;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.epoch++;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.token=0;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.size--;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.signature++;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.protocol++;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.mode=static_cast<Mode>(4);assert(!valid(bad,123,789,456,10000));
    bad=r;bad.deadline_ms=9999;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.deadline_ms=130001;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.functions[0]=1;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.functions[0]=0x800000000000ULL;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.functions[RunningBigApp]=0;bad.functions[SetControllerFocus]=0;assert(valid(bad,123,789,456,10000)); // optional: may be missing
    bad=r;bad.functions[ClassValueSize]=0;assert(valid(bad,123,789,456,10000));
    bad=r;bad.functions[0]=0;assert(!valid(bad,123,789,456,10000));
    // The trampoline pool is optional, but a half-filled or odd one is refused.
    bad=r;bad.trampoline_pool=0x200000;bad.trampoline_pool_size=0x4000;assert(valid(bad,123,789,456,10000));
    bad.trampoline_pool=0x200001;assert(!valid(bad,123,789,456,10000));
    bad.trampoline_pool=0;assert(!valid(bad,123,789,456,10000));
    bad=r;bad.trampoline_pool=0x200000;assert(!valid(bad,123,789,456,10000));
    char directory[]="/tmp/overlay-poc-test-XXXXXX";assert(mkdtemp(directory));
    assert(write_file(directory,"request.bin",r));Request copy;assert(read_file(directory,"request.bin",copy));assert(copy.token==r.token);
    char file[256];path(file,sizeof file,directory,"request.bin");FILE* extra=std::fopen(file,"ab");assert(extra);std::fputc(1,extra);std::fclose(extra);
    assert(!read_file(directory,"request.bin",copy));std::remove(file);assert(!rmdir(directory));
    alignas(16) std::uint8_t expected[16]{},desired[16];std::memset(desired,0x5a,16);
    alignas(16) std::uint8_t block[16]{};assert(replace16(block,expected,desired));assert(!replace16(block,expected,desired));
    assert(!replace16(block+1,expected,desired));assert(replace16(block,desired,expected));
    const std::uint8_t rip_relative[]={0x48,0x8b,0x05,0,0,0,0},relative_call[]={0xe8,0,0,0,0};
    assert(!home_bridge::decode_relocatable_instruction(rip_relative,sizeof rip_relative));
    assert(!home_bridge::decode_relocatable_instruction(relative_call,sizeof relative_call));
    // R9-29: valid destination addresses whose little-endian bytes include FF 25 must pass.
    {std::uint8_t jump[16]{};const void* target=reinterpret_cast<const void*>(std::uintptr_t(0x0000123425ff5678ULL));
     absolute_jump(jump,target);check_jump(jump,target);}
    const int protections[]={PROT_READ|PROT_EXEC,PROT_EXEC};
    for(int original_prot:protections){
        active=Hook{};observed=0;
        mapped_size=std::size_t(sysconf(_SC_PAGESIZE));mapped=mmap(nullptr,mapped_size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(mapped!=MAP_FAILED);
        auto* code=static_cast<std::uint8_t*>(mapped);
        reported_prot=original_prot;
        for(std::size_t length=12;length<=16;length++){
            assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));std::memset(code,0xcc,16);
            std::memset(code,0x90,length-10);code[length-10]=0x49;code[length-9]=0xbb;
            std::memset(code+length-8,0,8);
            assert(native_patch_length(code)==length);assert(!host_mprotect(mapped,mapped_size,original_prot));
            Hook prepared;assert(prepare_hook(prepared,mapped,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
            assert(mapped_prot==original_prot);check_jump(prepared.after,reinterpret_cast<void*>(&replacement));
            for(std::size_t i=12;i<length;i++)assert(prepared.after[i]==0x90);
            for(std::size_t i=length;i<16;i++)assert(prepared.after[i]==prepared.before[i]);
            check_preserving_jump(static_cast<std::uint8_t*>(prepared.trampoline)+length,code+length);
            assert(!munmap(prepared.trampoline,prepared.page_size));
        }
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));
        std::memset(code,0x90,32);code[0]=0x31;code[1]=0xc0; // xor eax,eax
        code[12]=0x83;code[13]=0xc0;code[14]=0x07;code[15]=0xc3; // add eax,7; ret
        assert(!host_mprotect(mapped,mapped_size,original_prot));
        Hook rax;assert(prepare_hook(rax,mapped,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
        assert(reinterpret_cast<int(*)()>(rax.trampoline)()==7);
        assert(!munmap(rax.trampoline,rax.page_size));
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));std::memset(code,0x90,16);code[11]=0xc3;
        assert(!host_mprotect(mapped,mapped_size,original_prot));
        Hook invalid;assert(!prepare_hook(invalid,mapped,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
        assert(mapped_prot==original_prot);
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));
        std::memset(code,0x90,16);
        // Isolated executable fixture, never a system process: push rbp; mov rbp,rsp;
        // NOPs; increment caller's integer; pop rbp; ret.
        code[0]=0x55;code[1]=0x48;code[2]=0x89;code[3]=0xe5;code[16]=0xff;code[17]=0x07;code[18]=0x5d;code[19]=0xc3;
        assert(!host_mprotect(mapped,mapped_size,original_prot));
        if(original_prot==PROT_EXEC){
            Hook pending;restore_prot=original_prot;deny_restore=true;
            assert(!prepare_hook(pending,mapped,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
            assert(!pending.installed&&!pending.target&&pending.restore_pending);
            assert(pending.page==mapped&&pending.page_size==mapped_size&&pending.original_prot==original_prot);
            assert(!restore_hook_protection(pending)&&pending.restore_pending);
            deny_restore=false;assert(restore_hook_protection(pending)&&!pending.restore_pending);
            assert(mapped_prot==original_prot);
        }
        Hook refused;reported_prot=PROT_READ|PROT_WRITE;assert(!prepare_hook(refused,mapped,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
        reported_prot=PROT_READ|PROT_EXEC;assert(!prepare_hook(refused,code+1,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
        reported_prot=original_prot;deny_trampoline=true;
        assert(!prepare_hook(refused,mapped,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
        assert(mapped_prot==original_prot);deny_trampoline=false;
        assert(prepare_hook(active,mapped,reinterpret_cast<void*>(&replacement),query,host_mprotect,host_mmap,host_munmap));
        assert(mapped_prot==original_prot);check_jump(active.after,reinterpret_cast<void*>(&replacement));
        assert(!active.was_installed); // preparation alone must not count as patched
        assert(!install_hook(active,refused_query));assert(mapped_prot==original_prot);
        deny_write=true;assert(!install_hook(active,query));assert(mapped_prot==original_prot);deny_write=false;
        int n=0;reinterpret_cast<void(*)(int*)>(mapped)(&n);assert(n==1&&observed==0);
        assert(install_hook(active,query));assert(active.was_installed&&mapped_prot==original_prot);
        reinterpret_cast<void(*)(int*)>(mapped)(&n);assert(n==2&&observed==1);
        assert(!remove_hook(active,refused_query));assert(mapped_prot==original_prot);
        deny_write=true;assert(!remove_hook(active,query));assert(mapped_prot==original_prot);deny_write=false;
        assert(remove_hook(active,query));assert(active.was_installed&&!active.installed&&mapped_prot==original_prot);
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_EXEC));
        assert(!std::memcmp(mapped,active.before,16));
        assert(!host_mprotect(mapped,mapped_size,original_prot));
        reinterpret_cast<void(*)(int*)>(mapped)(&n);assert(n==3&&observed==1);
        assert(install_hook(active,query));assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));
        std::uint8_t foreign[16];std::memcpy(foreign,active.after,16);foreign[15]^=1;std::memcpy(mapped,foreign,16);
        assert(!host_mprotect(mapped,mapped_size,original_prot));
        // Foreign bytes: teardown succeeds as a pass-through and leaves them alone.
        assert(remove_hook(active,query)&&!active.installed&&active.passthrough);assert(mapped_prot==original_prot);
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_EXEC));assert(!std::memcmp(mapped,foreign,16));
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));std::memcpy(mapped,active.before,16);
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));
        code[15]^=1;assert(!host_mprotect(mapped,mapped_size,original_prot));
        assert(!install_hook(active,query));assert(mapped_prot==original_prot&&!active.installed);
        restore_prot=original_prot;deny_restore=true;
        assert(!install_hook(active,query)); // CAS fails on foreign bytes, restore still pending
        assert(!active.installed&&active.restore_pending);
        assert(!remove_hook(active,query)&&active.restore_pending);
        deny_restore=false;assert(remove_hook(active,query)&&!active.restore_pending);
        assert(!host_mprotect(mapped,mapped_size,PROT_READ|PROT_WRITE));std::memcpy(mapped,active.before,16);
        assert(!host_mprotect(mapped,mapped_size,original_prot));
        deny_restore=true;assert(!install_hook(active,query));
        assert(active.installed&&active.restore_pending);
        assert(!remove_hook(active,query)&&!active.installed&&active.restore_pending);
        deny_restore=false;assert(restore_hook_protection(active)&&!active.restore_pending);
        assert(mapped_prot==original_prot);
        munmap(active.trampoline,active.page_size);munmap(mapped,mapped_size);
    }
    std::puts("PASS: protocol identity/deadline guards, exact files, atomic ownership, instruction rejection, 12..16-byte register jumps, RX/exec-only hook/trampoline/restore and refusal cleanup, trampoline pool, 5/12/14-byte detour chaining, stacked teardown, ShellUI lock; no console calls");
}
