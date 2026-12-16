#!/usr/bin/env bash
set -Eeuo pipefail
[[ $# == 2 && -f "$1" ]] || { echo "Usage: $0 input.asmbin output.meta" >&2; exit 2; }
[[ "$1" != "$2" && ! "$1" -ef "$2" ]] || exit 2
tmp=$(mktemp -d)
out=$(mktemp "$(dirname "$2")/.model-meta.XXXXXXXX")
trap 'rm -rf "$tmp"; rm -f "$out"' EXIT
cat > "$tmp/manifest.c" <<'META_C'
#include <stdint.h>
#include <stdio.h>
#include <inttypes.h>
int main(int argc,char **argv){
  static unsigned char b[1048576];uint64_t hash=UINT64_C(14695981039346656037),n=0;
  if(argc!=2)return 2;
  FILE *f=fopen(argv[1],"rb");if(!f)return 2;
  size_t got;
  while((got=fread(b,1,sizeof b,f))){
    for(size_t i=0;i<got;i++){hash^=b[i];hash*=UINT64_C(1099511628211);}
    n+=got;
    if(n>UINT64_C(0x80000000)){fclose(f);return 3;}
  }
  if(ferror(f)||fclose(f)||n<128||!hash)return 3;
  for(unsigned i=0;i<8;i++)if(putchar((unsigned char)(n>>(8*i)))==EOF)return 4;
  for(unsigned i=0;i<8;i++)if(putchar((unsigned char)(hash>>(8*i)))==EOF)return 4;
  fprintf(stderr,"bytes=%" PRIu64 " fnv=0x%016" PRIX64 "\n",n,hash);
  return fflush(stdout)!=0;
}
META_C
"${CC:-cc}" -O2 "$tmp/manifest.c" -o "$tmp/manifest"
"$tmp/manifest" "$1" > "$out"
test "$(stat -c %s "$out")" = 16
chmod 644 "$out"
mv -T -- "$out" "$2"
