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
  unsigned char *data=malloc(100000);
  for(int i=0;i<100000;i++)data[i]=(unsigned char)(i*31+7);
  printf("create /big.dat = %d\n",oc_ntfs_create_file(vol,"/big.dat"));
  printf("write 100000B = %lld\n",(long long)oc_ntfs_write_file(vol,"/big.dat",0,data,100000));
  oc_ntfs_stats_t s; oc_ntfs_get_stats(vol,&s);
  printf("clus_alloc=%llu mft_wr=%llu\n",(unsigned long long)s.clusters_allocated,(unsigned long long)s.mft_records_written);
  oc_ntfs_stat_t st; oc_ntfs_stat(vol,"/big.dat",&st);
  printf("stat size=%llu\n",(unsigned long long)st.size);
  unsigned char *back=malloc(100001); memset(back,0,100001);
  oc_ntfs_s64 g=oc_ntfs_read_file(vol,"/big.dat",0,back,100000);
  printf("readback=%lld verify=%s\n",(long long)g, (g==100000&&memcmp(data,back,100000)==0)?"IDENTICAL":"DIFFER");
  free(data);free(back);
  oc_ntfs_umount(vol);fclose(g_f);return 0;}
