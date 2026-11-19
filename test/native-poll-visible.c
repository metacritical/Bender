/* AI-authored exact drift/lifetime test for optional poll visibility. */
#include "state.h"
#include <bender-native-poll.h>
#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static void compare(int condition,int suspend,int quantum,int remaining) {
    BenderNativePollView view;
    assert(bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof view,&view)>=0);
    bender_vm.auto_suspend=suspend;bender_vm.quantum=quantum;bender_vm.quantum_remaining=remaining;
    int expected=bender_native_poll(condition),after=bender_vm.quantum_remaining;
    bender_vm.auto_suspend=suspend;bender_vm.quantum=quantum;bender_vm.quantum_remaining=remaining;
    int actual=bender_native_poll_visible(&view,condition);
    assert(expected==actual && after==bender_vm.quantum_remaining);
}
static void *worker(void *unused) {
    (void)unused;
    bender_init();
    BenderNativePollView view;
    bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof view,&view);
    for(int k=0;k<100;k++) {
        bender_vm.auto_suspend=k%3==0;bender_vm.quantum=k%2;bender_vm.quantum_remaining=3;
        int expected=bender_native_poll(1),after=bender_vm.quantum_remaining;
        bender_vm.quantum_remaining=3;
        assert(bender_native_poll_visible(&view,1)==expected);
        assert(bender_vm.quantum_remaining==after);
    }
    if(view.auto_suspend)assert(view.auto_suspend==&bender_vm.auto_suspend);
    bender_deinit();return NULL;
}
int main(void) {
    assert(!bender_init());
    int values[]={INT32_MIN+1,-10,-1,0,1,2,3,INT32_MAX};
    int count=0;
    for(int c=0;c<2;c++)for(int a=0;a<2;a++)for(int q=0;q<2;q++)for(int k=0;k<8;k++) {
        compare(c,a,q,values[k]);count++;
    }
    /* Mutable fields changed between polls are never cached. */
    BenderNativePollView view;
    bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof view,&view);
    for(int k=0;k<100;k++)compare(k%2,k%3==0,k%2,k%7-3);
    struct { unsigned char pre[16]; BenderNativePollView view; unsigned char post[16]; } storage,before;
    memset(&storage,0xa5,sizeof storage);memcpy(&before,&storage,sizeof before);
    assert(!bender_native_poll_view(999,sizeof storage.view,&storage.view));
    assert(!memcmp(&storage,&before,sizeof storage));
    assert(!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,0,&storage.view));
    assert(!memcmp(&storage,&before,sizeof storage));
    assert(!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof storage.view-1,&storage.view));
    assert(!memcmp(&storage,&before,sizeof storage));
    assert(!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof storage.view+1,&storage.view));
    assert(!memcmp(&storage,&before,sizeof storage));
    assert(!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof storage.view,NULL));
    pthread_t threads[3];for(int k=0;k<3;k++)assert(!pthread_create(threads+k,NULL,worker,NULL));
    for(int k=0;k<3;k++)assert(!pthread_join(threads[k],NULL));
    /* Original helper signed decrement has no defined INT32_MIN enabled
     * quantum case. Do not invent wrap semantics; safe short circuits test it. */
    compare(0,0,1,INT32_MIN);compare(1,1,1,INT32_MIN);compare(1,0,0,INT32_MIN);
    bender_deinit();assert(!bender_init());compare(1,0,1,1);bender_deinit();
    printf("visible poll drift/lifetime passed cases=%d + mutations/threads/reinit\n",count+103);
    return 0;
}
