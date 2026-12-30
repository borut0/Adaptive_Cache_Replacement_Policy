/* Tests execute the production cache.c, including its fast-hit path. */
#include "../config_cache/cache.c"

static unsigned int memory_access(enum mem_cmd cmd, md_addr_t addr, int size,
                                 struct cache_blk_t *blk, tick_t now)
{
  (void)addr; (void)now;
  if (cmd == Read) memset(blk->data, 0, size);
  return 1;
}

static struct cache_t *create(enum cache_policy policy, int sets, int ways)
{
  return cache_create("test", sets, 32, 1, 0, ways, policy, memory_access, 1);
}

static void access_line(struct cache_t *cp, unsigned int line)
{
  unsigned int value = 0;
  cache_access(cp, Read, (md_addr_t)line * 32, &value, sizeof(value),
               cp->total_accesses * 10, NULL, NULL);
  assert((unsigned long)(cp->hits + cp->misses) == cp->total_accesses);
}

static struct cache_blk_t *block(struct cache_t *cp, unsigned int line)
{
  struct cache_blk_t *b;
  md_addr_t addr = (md_addr_t)line * 32;
  for (b = cp->sets[CACHE_SET(cp,addr)].way_head; b; b = b->way_next)
    if ((b->status & CACHE_BLK_VALID) && b->tag == CACHE_TAG(cp,addr)) return b;
  return NULL;
}

static void destroy(struct cache_t *cp)
{
  int s;
  for (s=0;s<cp->nsets;s++) free(cp->sets[s].hash);
  free(cp->data); free(cp->name); free(cp);
}

static void basic(enum cache_policy policy, int ways)
{
  struct cache_t *cp = create(policy, 1, ways);
  int i;
  /* Address zero must miss on a new cache; every way must fill. */
  for (i=0;i<ways;i++) access_line(cp, i);
  assert(cp->misses == ways && cp->replacements == 0);
  for (i=0;i<ways;i++) assert(block(cp,i));
  for (i=0;i<ways;i++) access_line(cp,i);
  assert(cp->hits == ways);
  cache_config(cp, stdout);
  destroy(cp);
}

static void victims(void)
{
  struct cache_t *cp = create(FIFO,1,2);
  access_line(cp,0); access_line(cp,1); access_line(cp,0); access_line(cp,2);
  assert(!block(cp,0) && block(cp,1) && block(cp,2));
  access_line(cp,3); assert(!block(cp,1) && block(cp,2) && block(cp,3));
  destroy(cp);
  cp = create(LRU,1,2);
  access_line(cp,0); access_line(cp,1); access_line(cp,0); access_line(cp,2);
  assert(block(cp,0) && !block(cp,1) && block(cp,2)); destroy(cp);
  cp = create(MRU,1,2);
  access_line(cp,0); access_line(cp,1); access_line(cp,0); access_line(cp,2);
  assert(!block(cp,0) && block(cp,1) && block(cp,2)); destroy(cp);
  cp = create(LFU,1,2);
  access_line(cp,0); access_line(cp,1);
  access_line(cp,0); access_line(cp,0); access_line(cp,0);
  assert(block(cp,0)->access_count == 4); /* normal and fast hits */
  access_line(cp,2); assert(block(cp,0) && !block(cp,1));
  assert(block(cp,2)->access_count == 1); destroy(cp);
}

static void aging(void)
{
  int kind, i;
  for(kind=0;kind<3;kind++) {
    struct cache_t *cp=create(LFU,2,2);
    for(i=0;i<4096;i++) access_line(cp, kind==0 ? i*2 : kind==1 ? i%2 : 0);
    assert(cp->seq_accesses+cp->reuse_accesses+cp->random_accesses <= 2048);
    if(kind==2) assert(block(cp,0)->access_count == 2048);
    destroy(cp);
  }
}

static void selector(void)
{
  struct cache_t *cp=create(ADAPTIVE,1,2);
  enum cache_policy expected[]={LRU,FIFO,Random,LFU,MRU,Random};
  unsigned int values[][3]={{0,80,20},{80,0,20},{0,0,100},
                            {20,40,40},{40,20,40},{30,30,40}};
  int i;
  for(i=0;i<6;i++) {
    cp->seq_accesses=values[i][0]; cp->reuse_accesses=values[i][1];
    cp->random_accesses=values[i][2];
    assert(adaptive_select_policy(cp)==expected[i]);
  }
  cp->seq_accesses=cp->reuse_accesses=cp->random_accesses=0;
  assert(adaptive_select_policy(cp)==LRU);
  access_line(cp,0); assert(cp->last_active_policy==Random);
  access_line(cp,0); access_line(cp,0);
  assert(cp->last_active_policy==LRU && cp->adaptive_switches==2); /* Random -> LFU -> LRU */
  destroy(cp);
}

static void flush_and_data(void)
{
  struct cache_t *cp=create(LFU,1,4);
  unsigned int value=123, readback=0;
  access_line(cp,0);
  cache_access(cp,Write,0,&value,4,20,NULL,NULL);
  cache_access(cp,Read,0,&readback,4,30,NULL,NULL);
  assert(readback==123 && block(cp,0)->access_count==3);
  block(cp,0)->access_count=UINT_MAX;
  access_line(cp,0); assert(block(cp,0)->access_count==UINT_MAX);
  cache_flush_addr(cp,0,50); assert(!block(cp,0));
  assert(cp->writebacks==1);
  access_line(cp,0); assert(block(cp,0)->access_count==1);
  cache_flush(cp,80); assert(!block(cp,0));
  access_line(cp,0); assert(block(cp,0)->access_count==1);
  destroy(cp);
}

/* Independent array-based oracle: no production way-list or victim helpers. */
static void reference_traces(void)
{
  enum cache_policy policies[]={LRU,FIFO,MRU,LFU};
  int policy, i, s, w;
  for(policy=0;policy<4;policy++) {
    struct {int line; unsigned int count; int born, used;} ref[2][8];
    struct cache_t *cp=create(policies[policy],2,8);
    unsigned int rng=17, line=0;
    for(s=0;s<2;s++) for(w=0;w<8;w++) ref[s][w].line=-1;
    for(i=1;i<=20000;i++) {
      int found=-1, victim=-1;
      counter_t before=cp->hits;
      rng=rng*1664525u+1013904223u;
      if(i%5) line=(rng>>16)%48; /* includes repeated fast hits */
      s=line%2;
      for(w=0;w<8;w++) if(ref[s][w].line==(int)line) found=w;
      access_line(cp,line);
      assert(cp->hits-before == (found>=0));
      if(found<0) {
        for(w=0;w<8;w++) if(ref[s][w].line<0) {victim=w;break;}
        if(victim<0) {
          victim=0;
          for(w=1;w<8;w++) {
            int better=0;
            if(policies[policy]==LRU) better=ref[s][w].used<ref[s][victim].used;
            if(policies[policy]==MRU) better=ref[s][w].used>ref[s][victim].used;
            if(policies[policy]==FIFO) better=ref[s][w].born<ref[s][victim].born;
            if(policies[policy]==LFU) better=ref[s][w].count<ref[s][victim].count ||
              (ref[s][w].count==ref[s][victim].count && ref[s][w].used>ref[s][victim].used);
            if(better) victim=w;
          }
        }
        ref[s][victim].line=line; ref[s][victim].count=0;
        ref[s][victim].born=i; found=victim;
      }
      ref[s][found].used=i; ref[s][found].count++;
      if(i%4096==0) for(s=0;s<2;s++) for(w=0;w<8;w++) ref[s][w].count/=2;
      for(s=0;s<2;s++) for(w=0;w<8;w++) if(ref[s][w].line>=0) {
        struct cache_blk_t *b=block(cp,ref[s][w].line);
        assert(b && b->access_count==ref[s][w].count);
      }
    }
    destroy(cp);
  }
  puts("PASS: 80,000 accesses match independent FIFO/LRU/MRU/LFU oracle");
}

int main(void)
{
  enum cache_policy policies[]={LRU,FIFO,MRU,LFU,Random,ADAPTIVE};
  int i;
  for(i=0;i<6;i++) { basic(policies[i],1); basic(policies[i],4); basic(policies[i],8); }
  victims(); aging(); selector(); flush_and_data(); reference_traces();
  puts("PASS: all cache policy regression checks");
  return 0;
}
