/* AI-authored scratch host insertion, after the ordinary successful live call. */
    if (!u || kind!=2 || arity!=3 || nums[0]!=1 || nums[1]!=100001 || nums[2]!=0) abort();
#ifdef SCREEN_WITNESS
    extern void bender_screen_start(void), bender_screen_finish(void);
    bender_screen_start();
    const int rounds=1, repeats=37;
#else
    const int rounds=12, repeats=192;
#endif
    extern void bender_screen_set(int);
    extern uint64_t bender_screen_tasks(void);
    const int budgets[]={100,200,400,1600,1000000,0};
    const int order[]={0,1,5,2,4,3};
    for (int k=0;k<rounds;k++) {
        for (int j=0;j<6;j++) {
            int q=budgets[(order[k<6 ? j : 5-j]+k)%6];
#ifdef SCREEN_WITNESS
            if (q!=200) continue;
#endif
            bender_screen_set(q);
            uint64_t ent=u->entries(), runs=bender_screen_tasks(), ret=bender_native_exit_stat(JOP_RETURN);
            double start=now_ms();
            for (int r=0;r<repeats;r++) {
                if (!apply(env,fn,arity,args,&res) || memcmp(&res,&reference,sizeof(res))) abort();
            }
            double ms=now_ms()-start;
            printf("sample_%d_%d %.9f %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",k,q,ms/repeats,
                   u->entries()-ent,bender_screen_tasks()-runs,bender_native_exit_stat(JOP_RETURN)-ret);
        }
    }
    bender_screen_set(200);
#ifdef SCREEN_WITNESS
    bender_screen_finish();
#endif
