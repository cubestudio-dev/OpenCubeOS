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
int main(int c,char**v){
  if(c<3){printf("usage: %s <img> <MB>\n",v[0]);return 1;}
  long mb=atol(v[2]);
  FILE*o=fopen(v[1],"wb");
  /* create sparse file of the requested size */
  if(fseek(o,(long)(mb*1024*1024-1),SEEK_SET)!=0){perror("seek");return 1;}
  fputc(0,o); fclose(o);
  g_f=fopen(v[1],"r+b"); if(!g_f){perror("open");return 1;}
  oc_ntfs_env_t env={NULL,rd,wr,al,fr};
  oc_ntfs_mkfs_params_t p; memset(&p,0,sizeof p);
  oc_ntfs_mkfs_defaults((oc_ntfs_u64)mb*1024*1024/512,&p);
  p.total_sectors=(oc_ntfs_u64)mb*1024*1024/512;
  p.volume_label="OCFMT";
  printf("formatting %ld MB: bps=%u spc=%u total_sectors=%llu\n",
    mb,p.bytes_per_sector,p.sectors_per_cluster,(unsigned long long)p.total_sectors);
  int rc=oc_ntfs_mkfs(&env,&p);
  printf("mkfs rc=%d (%s)\n",rc,rc==0?"OK":"FAIL");
  fclose(g_f);
  if(rc) return 1;
  /* now mount it back with our own reader */
  g_f=fopen(v[1],"r+b"); oc_ntfs_env_t env2={NULL,rd,wr,al,fr};
  oc_ntfs_vol_t*vol=NULL;
  rc=oc_ntfs_mount(&env2,1,&vol);
  printf("remount=%d\n",rc);
  if(rc==0){
    oc_ntfs_geometry_t g; oc_ntfs_geometry(vol,&g);
    printf("  geometry: clus=%u rec=%u idx=%u mft_lcn=%lld total_clus=%llu\n",
      g.cluster_size,g.mft_record_size,g.index_record_size,
      (long long)g.mft_lcn,(unsigned long long)g.total_clusters);
    printf("  root listing:\n");
    for(oc_ntfs_u32 i=0;;i++){oc_ntfs_dirent_t de;
      int r=oc_ntfs_readdir(vol,"/",i,&de);
      if(r==1){printf("    (%u entries)\n",i);break;}
      if(r<0){printf("    ERR %d\n",r);break;}
      printf("    %-12s size=%llu dir=%u\n",de.name,(unsigned long long)de.size,de.is_dir);}
    oc_ntfs_umount(vol);
  }
  fclose(g_f);
  return rc?1:0;
}
