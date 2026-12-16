#ifndef BM19_RAMFS_H
#define BM19_RAMFS_H
/* Minimal read-only RAM file table. Borrow backing storage, never copy model
 * bytes. Mount owner validates the memory extent and content before publishing.
 * An entry is immutable until the owner explicitly unmounts it (future step). */
#define RAMFS_CAP 8
typedef unsigned long long RamSize;
typedef struct {
 const char *path;
 const unsigned char *data;
 RamSize bytes, hash;
} RamFile;
typedef struct { unsigned count; RamFile file[RAMFS_CAP]; } RamFS;
static inline int ramfs_path_eq(const char *a,const char *b){
 if(!a||!b)return 0;
 while(*a&&*a==*b){a++;b++;}
 return *a==*b;
}
static inline const RamFile *ramfs_open(const RamFS *fs,const char *path){
 if(!fs||fs->count>RAMFS_CAP)return 0;
 for(unsigned i=0;i<fs->count;i++)if(ramfs_path_eq(fs->file[i].path,path))return fs->file+i;
 return 0;
}
static inline int ramfs_add(RamFS *fs,const char *path,const void *data,RamSize n,RamSize hash){
 if(!fs||fs->count>=RAMFS_CAP||!path||path[0]!='/'||!path[1]||(!data&&n)||ramfs_open(fs,path))return 0;
 fs->file[fs->count++]=(RamFile){path,(const unsigned char*)data,n,hash};
 return 1;
}
/* Mount-owner only: remove metadata, backing storage remains caller-owned. */
static inline int ramfs_remove(RamFS *fs,const char *path){
 if(!fs||fs->count>RAMFS_CAP)return 0;
 for(unsigned i=0;i<fs->count;i++)if(ramfs_path_eq(fs->file[i].path,path)){
  for(unsigned j=i+1;j<fs->count;j++)fs->file[j-1]=fs->file[j];
  fs->file[--fs->count]=(RamFile){0};return 1;
 }
 return 0;
}
static inline int ramfs_read(const RamFile *f,RamSize off,void *dst,RamSize count){
 if(!f||off>f->bytes||count>f->bytes-off||(!dst&&count)||(!f->data&&count))return 0;
 unsigned char *d=dst;for(RamSize i=0;i<count;i++)d[i]=f->data[off+i];
 return 1;
}
#endif
