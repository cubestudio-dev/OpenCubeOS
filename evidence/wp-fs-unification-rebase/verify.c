#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "oc_fs_ntfs.h"
static FILE *g_f;
static int rd(void*c,oc_ntfs_u64 o,void*b,oc_ntfs_u32 l){(void)c;if(fseek(g_f,(long)o,SEEK_SET))return -1;return fread(b,1,l,g_f)==l?0:-1;}
static int wr(void*c,oc_ntfs_u64 o,const void*b,oc_ntfs_u32 l){(void)c;if(fseek(g_f,(long)o,SEEK_SET))return -1;return fwrite(b,1,l,g_f)==l?0:-1;}
static void*al(void*c,oc_ntfs_u32 n){(void)c;return malloc(n);}
static void fr(void*c,void*p){(void)c;free(p);}
static int cmp(const char*img,oc_ntfs_vol_t*v,const char*path,const char*ref){
  FILE*f=fopen(ref,"rb"); if(!f){printf("  %s: no reference\n",path);return 1;}
  fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET);
  unsigned char*o=malloc(n),*m=malloc(n+1);
  if(fread(o,1,n,f)!=(size_t)n){printf("  %s: ref read fail\n",path);fclose(f);free(o);free(m);return 1;}
  fclose(f);
  memset(m,0,n+1);
  oc_ntfs_s64 got=oc_ntfs_read_file(v,path,0,m,(oc_ntfs_u32)n);
  int ok = (got==n) && (memcmp(o,m,n)==0);
  printf("  %-24s %ld bytes  read=%lld  %s\n",path,n,(long long)got, ok?"IDENTICAL":"DIFFER");
  free(o);free(m); return ok?0:1;
}
int main(int c,char**v){
  (void)c;
  g_f=fopen(v[1],"r+b"); oc_ntfs_env_t env={NULL,rd,wr,al,fr};
  oc_ntfs_vol_t*vol=NULL;
  if(oc_ntfs_mount(&env,1,&vol)){printf("mount fail\n");return 1;}
  printf("=== byte-exact read verification ===\n");
  int bad=0;
  bad+=cmp(v[1],vol,"/hello.txt","/tmp/orig_hello.txt");
  bad+=cmp(v[1],vol,"/subdir/nested.txt","/tmp/orig_nested.txt");
  bad+=cmp(v[1],vol,"/big.bin","/tmp/orig_big.bin");
  /* chunked read of big.bin: prove offset handling */
  {
    FILE*f=fopen("/tmp/orig_big.bin","rb");
    fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET);
    unsigned char*o=malloc(n); if(fread(o,1,n,f)!=(size_t)n){}
    fclose(f);
    int chunks_ok=1;
    for(long off=0;off<n;off+=777){
      unsigned char b[777]; long want=n-off; if(want>777)want=777;
      oc_ntfs_s64 g=oc_ntfs_read_file(vol,"/big.bin",(oc_ntfs_u64)off,b,(oc_ntfs_u32)want);
      if(g!=want||memcmp(b,o+off,(size_t)want)!=0){chunks_ok=0;printf("  chunk@%ld FAIL (got %lld want %ld)\n",off,(long long)g,want);break;}
    }
    printf("  chunked reads (777B stride): %s\n",chunks_ok?"ALL MATCH":"FAILED");
    if(!chunks_ok)bad++;
    free(o);
  }
  oc_ntfs_stats_t st; oc_ntfs_get_stats(vol,&st);
  printf("\n=== stats ===\n");
  printf("  mft_read=%llu fixups=%llu runs=%llu resident=%llu nonresident=%llu\n",
    (unsigned long long)st.mft_records_read,(unsigned long long)st.fixups_applied,
    (unsigned long long)st.runs_walked,(unsigned long long)st.resident_reads,
    (unsigned long long)st.nonresident_reads);
  oc_ntfs_umount(vol); fclose(g_f);
  printf("\n%s\n", bad?"FAILURES":"ALL READ VERIFICATION PASSED");
  return bad?1:0;
}
