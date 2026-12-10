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
int main(int c,char**v){(void)c;
  g_f=fopen(v[1],"r+b"); oc_ntfs_env_t env={NULL,rd,wr,al,fr};
  oc_ntfs_vol_t*vol=NULL; oc_ntfs_mount(&env,1,&vol);
  printf("mkdir /d = %d\n",oc_ntfs_mkdir(vol,"/d"));
  printf("readdir /d[0] = %d (expect 1=empty)\n",oc_ntfs_readdir(vol,"/d",0,(oc_ntfs_dirent_t[]){0}));
  oc_ntfs_dirent_t de;
  printf("create /d/f = %d\n",oc_ntfs_create_file(vol,"/d/f"));
  int r=oc_ntfs_readdir(vol,"/d",0,&de);
  printf("readdir /d[0] after create = %d",r);
  if(r==0)printf(" name=%s dir=%u size=%llu",de.name,de.is_dir,(unsigned long long)de.size);
  printf("\n");
  oc_ntfs_stat_t st;
  printf("stat /d/f = %d\n",oc_ntfs_stat(vol,"/d/f",&st));
  unsigned char d[100]; memset(d,0x5a,100);
  printf("write /d/f 100B = %lld\n",(long long)oc_ntfs_write_file(vol,"/d/f",0,d,100));
  oc_ntfs_stats_t s2; oc_ntfs_get_stats(vol,&s2);
  printf("clus_alloc=%llu mft_wr=%llu\n",(unsigned long long)s2.clusters_allocated,(unsigned long long)s2.mft_records_written);
  oc_ntfs_umount(vol);fclose(g_f);return 0;}
