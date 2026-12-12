#!/usr/bin/env python3
"""STEP260 experimental streaming Gemma text exporter + bounded exact verifier.
Standalone lab: not an ISO or an installation package.
"""
import argparse
import json
import math
import os
import shutil
import struct
from pathlib import Path
import numpy as np
from export_weights import quantize_matrix_q8_0_row_split, pad64

HEADER = struct.Struct('<4s9I2f4I6Q2IfI')
KEYS = ('hidden_size','intermediate_size','num_hidden_layers','num_attention_heads',
        'num_key_value_heads','head_dim','vocab_size')
PROFILES = {(640,2048,18,4,1,256,262144):3,
            (1152,6912,26,4,1,256,262144):3,
            (2560,10240,34,8,4,256,262208):4}
NORMS = ('input_layernorm','self_attn.q_norm','self_attn.k_norm',
         'post_attention_layernorm','pre_feedforward_layernorm','post_feedforward_layernorm')
PROJS = ('self_attn.q_proj','self_attn.k_proj','self_attn.v_proj','self_attn.o_proj',
         'mlp.gate_proj','mlp.up_proj','mlp.down_proj')
MAX_HEADER = 100_000_000
MAX_TOKENIZER = 64*1024**2


def require(ok, message):
    if not ok:
        raise ValueError(message)


def unique(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f'Duplicate JSON key: {key}')
        result[key] = value
    return result


def read_json(path):
    require(path.stat().st_size <= MAX_HEADER, f'JSON too large: {path}')
    return json.loads(path.read_bytes(), object_pairs_hook=unique)


def profile(root):
    outer = read_json(root/'config.json')
    nested = outer.get('model_type') == 'gemma3'
    cfg = outer['text_config'] if nested else outer
    require(isinstance(cfg, dict), 'Invalid text configuration')
    # The original 4B IT checkpoint uses the Transformers 4.50 diff format.
    # Restore only documented defaults, for this known schema/profile only.
    # Never replace an explicitly supplied value (including null).
    # Reference: transformers v4.50.0, models/gemma3/configuration_gemma3.py.
    if (nested and outer.get('transformers_version') in ('4.50.0.dev0', '4.50.0')
            and cfg.get('model_type') == 'gemma3_text'
            and tuple(cfg.get(k) for k in KEYS[:3]) == (2560, 10240, 34)):
        defaults = {'num_attention_heads': 8, 'num_key_value_heads': 4,
                    'head_dim': 256, 'vocab_size': 262208,
                    'hidden_activation': 'gelu_pytorch_tanh',
                    'max_position_embeddings': 131072, 'rms_norm_eps': 1e-6,
                    'rope_theta': 1_000_000.0, 'rope_local_base_freq': 10_000.0,
                    'query_pre_attn_scalar': 256, 'sliding_window_pattern': 6,
                    'attention_bias': False, 'tie_word_embeddings': True,
                    'attn_logit_softcapping': None, 'final_logit_softcapping': None}
        missing = sorted(defaults.keys() - cfg.keys())
        cfg = {**defaults, **cfg}
        if missing:
            print('Gemma3 4.50 diff config: restored defaults: ' + ', '.join(missing), flush=True)
    require(all(k in cfg for k in KEYS),
            'Missing text profile fields: ' + ', '.join(k for k in KEYS if k not in cfg))
    dims = tuple(cfg[k] for k in KEYS)
    require(all(type(x) is int for x in dims) and dims in PROFILES and
            cfg.get('model_type') == 'gemma3_text', 'Unsupported text profile')
    version = PROFILES[dims]
    d,h,n,a,k,hd,v = dims
    expected = ['full_attention' if i%6==5 else 'sliding_attention' for i in range(n)]
    require(cfg.get('layer_types',expected)==expected and cfg.get('sliding_window_pattern',6)==6 and
            cfg.get('sliding_window')==(1024 if version==4 else 512) and
            cfg.get('rope_theta')==1_000_000 and cfg.get('rope_local_base_freq')==10_000 and
            cfg.get('rms_norm_eps')==1e-6 and cfg.get('query_pre_attn_scalar')==256 and
            cfg.get('hidden_activation')=='gelu_pytorch_tanh' and not cfg.get('attention_bias') and
            cfg.get('attn_logit_softcapping') is None and cfg.get('final_logit_softcapping') is None and
            cfg.get('tie_word_embeddings',True) is True and outer.get('tie_word_embeddings',True) is True and
            cfg.get('max_position_embeddings',0)>=2048, 'Unsupported config semantics')
    scaling = cfg.get('rope_scaling')
    require(scaling=={'factor':8.0,'rope_type':'linear'} if version==4 else scaling is None,
            'Unsupported RoPE scaling')
    require(not nested or version==4, 'Unexpected multimodal profile')
    return dims, version, nested


def groups(dims):
    d,h,n,a,k,hd,v=dims
    yield [('model.embed_tokens.weight',(v,d))]
    for i in range(n):
        p=f'model.layers.{i}.'
        yield [(p+s+'.weight',(hd if s in NORMS[1:3] else d,)) for s in NORMS]+[
            (p+s+'.weight',shape) for s,shape in zip(PROJS,((a*hd,d),(k*hd,d),(k*hd,d),
                                    (d,a*hd),(h,d),(h,d),(d,h)))]
    yield [('model.norm.weight',(d,))]


def tensor_header(path):
    with path.open('rb') as f:
        raw=f.read(8)
        require(len(raw)==8,'Truncated safetensors header')
        n=struct.unpack('<Q',raw)[0]
        require(0<n<=MAX_HEADER and n<=path.stat().st_size-8,'Invalid safetensors header length')
        meta=json.loads(f.read(n),object_pairs_hook=unique)
    end=path.stat().st_size-8-n
    ranges=[]
    for name,m in meta.items():
        if name=='__metadata__': continue
        start,stop=m['data_offsets']
        require(type(start) is int and type(stop) is int and 0<=start<=stop<=end, f'Bad range: {name}')
        ranges.append((start,stop))
    last=0
    for start,stop in sorted(ranges):
        require(start==last,'Overlapping or incomplete tensor ranges')
        last=stop
    require(last==end,'Unindexed safetensors payload')
    return meta,8+n


class Source:
    def __init__(self, root, dims, nested):
        shapes=dict(item for group in groups(dims) for item in group)
        index=root/'model.safetensors.index.json'
        if index.exists():
            mapping=read_json(index)['weight_map']
            require(isinstance(mapping,dict) and bool(mapping),'Empty weight index')
            files=sorted(set(mapping.values()))
        else:
            files=['model.safetensors']; mapping=None
        all_tensors={}
        for name in files:
            require(isinstance(name,str) and Path(name).name==name and name.endswith('.safetensors'),
                    'Unsafe shard filename')
            path=root/name
            meta,base=tensor_header(path)
            for key,m in meta.items():
                if key=='__metadata__': continue
                require(key not in all_tensors,f'Duplicate tensor: {key}')
                require(mapping is None or mapping.get(key)==name,f'Index mismatch: {key}')
                all_tensors[key]=(path,base,m)
        require(mapping is None or set(mapping)==set(all_tensors),'Missing indexed tensor')
        prefixes=('language_model.','model.language_model.','') if nested else ('',)
        # Newer HF layouts omit the inner "model." for model.language_model.
        candidates=[{name:p+name for name in shapes} for p in prefixes]
        if nested:
            candidates.append({name:'model.language_model.'+name.removeprefix('model.') for name in shapes})
        valid=[c for c in candidates if set(c.values())<=set(all_tensors)]
        require(len(valid)==1,'Missing or ambiguous text tensor namespace')
        chosen=valid[0]; extras=set(all_tensors)-set(chosen.values())
        allowed=('vision_tower.','multi_modal_projector.','model.vision_tower.','model.multi_modal_projector.')
        require(not extras or (nested and all(x.startswith(allowed) for x in extras)),
                'Unexpected tensor inventory (including untied lm_head)')
        self.tensors={}; self.skipped=len(extras)
        for name,shape in shapes.items():
            path,base,m=all_tensors[chosen[name]]
            start,stop=m['data_offsets']
            require(m['dtype']=='BF16' and tuple(m['shape'])==shape and stop-start==2*math.prod(shape),
                    f'Invalid BF16 shape/size: {name}')
            self.tensors[name]=(path,base+start,shape)

    def chunks(self,name,rows):
        path,start,shape=self.tensors[name]
        width=shape[-1]; count=shape[0] if len(shape)==2 else 1
        with path.open('rb') as f:
            f.seek(start)
            for i in range(0,count,rows):
                nr=min(rows,count-i); data=f.read(nr*width*2)
                require(len(data)==nr*width*2,f'Truncated data: {name}')
                x=(np.frombuffer(data,dtype='<u2').astype(np.uint32)<<16).view(np.float32)
                require(np.isfinite(x).all(),f'Nonfinite weights: {name}')
                yield x.reshape(nr,width) if len(shape)==2 else x


def aligned(x): return (x+63)&~63


def layout(dims,version,toklen):
    g=list(groups(dims)); ot=128 if version==3 else 192
    oe=aligned(ot+8+toklen)
    pos=oe; offsets={}
    for i,group in enumerate(g):
        if i==1: ol=pos
        if i==len(g)-1: of=pos
        start=pos
        for name,shape in group:
            if len(shape)==2: pos=aligned(pos)
            offsets[name]=pos
            pos+=math.prod(shape)*(4 if len(shape)==1 else 1)+ (math.prod(shape)//16 if len(shape)==2 else 0)
        pos=aligned(pos)
        if i==1: stride=pos-start
        if 1<=i<len(g)-1: require(pos-start==stride,'Layer stride mismatch')
    return (ot,oe,ol,stride,of,pos),offsets


def metadata(root):
    dims,version,nested=profile(root)
    src=Source(root,dims,nested)
    p=root/'tokenizer.json'; size=p.stat().st_size
    require(0<size<=MAX_TOKENIZER,'Invalid tokenizer size')
    tok=p.read_bytes()
    require(tok.startswith(b'{'),'Invalid tokenizer JSON prefix')
    # Full tokenizer semantics are checked in the separate tokenizer integration phase.
    require(isinstance(json.loads(tok),dict),'Invalid tokenizer JSON')
    sections,offsets=layout(dims,version,len(tok))
    head=HEADER.pack(b'ASML',version,*dims,2048,1e-6,1_000_000.,1,106,0,7,*sections,2,
                     1024 if version==4 else 512,10_000.,6)
    if version==4: head+=struct.pack('<f',8.0)+bytes(60)
    return src,tok,sections,offsets,head


def run(root,dest,mode,rows=256):
    require(1<=rows<=1024,'Rows per chunk must be 1..1024')
    src,tok,sections,offsets,head=metadata(root)
    ot,oe,ol,stride,of,size=sections
    print(f'ASMBIN v{struct.unpack_from("<I",head,4)[0]}: {size:,} bytes; text tensors={len(offsets)}; ignored vision tensors={src.skipped}; chunk rows={rows}',flush=True)
    if mode=='plan': return size
    if mode=='export':
        require(dest is not None,'Output required')
        dest.parent.mkdir(parents=True,exist_ok=True)
        tmp=dest.with_name(dest.name+'.partial')
        if dest.exists() or tmp.exists(): raise FileExistsError('Output or partial already exists')
        require(shutil.disk_usage(dest.parent).free>=size+512*1024**2,'Insufficient filesystem space')
        with tmp.open('xb') as f:
            f.write(head); f.write(struct.pack('<Q',len(tok))); f.write(tok); pad64(f)
            for name,offset in offsets.items():
                if f.tell()<offset: f.write(bytes(offset-f.tell()))
                require(f.tell()==offset,'Layout mismatch')
                for x in src.chunks(name,rows):
                    with np.errstate(divide='ignore',invalid='ignore',over='raise'):
                        packed=quantize_matrix_q8_0_row_split(x,'fp16') if x.ndim==2 else x.astype('<f4').tobytes()
                    f.write(packed)
                if name.endswith('mlp.down_proj.weight'): print(name,flush=True)
            pad64(f); require(f.tell()==size,'Output size mismatch'); f.flush(); os.fsync(f.fileno())
        # No overwrites: publish atomically via same-filesystem hard link, then remove partial.
        os.link(tmp,dest); tmp.unlink()
    elif mode=='verify':
        require(dest.stat().st_size==size,'File size mismatch')
        with dest.open('rb') as f:
            def check(raw): require(f.read(len(raw))==raw,f'Byte mismatch near {f.tell()}')
            def zero_to(pos):
                require(f.tell()<=pos and pos-f.tell()<64,'Bad padding range'); check(bytes(pos-f.tell()))
            check(head); check(struct.pack('<Q',len(tok))); check(tok); zero_to(oe)
            for name,offset in offsets.items():
                zero_to(offset)
                for x in src.chunks(name,rows):
                    if x.ndim==1: check(x.astype('<f4').tobytes()); continue
                    m,k=x.shape; b=x.reshape(m,k//32,32)
                    raw=f.read(m*(k+k//16)); require(len(raw)==m*(k+k//16),'Short matrix')
                    p=np.frombuffer(raw,dtype=np.uint8).reshape(m,-1)
                    q=p[:,:k].view(np.int8).reshape(b.shape)
                    s=np.ascontiguousarray(p[:,k:]).view('<f2').astype(np.float32)
                    expected=(np.max(np.abs(b),axis=2)/np.float32(127)).astype('<f2').astype(np.float32)
                    require(np.isfinite(s).all() and np.array_equal(s,expected),f'Scale mismatch: {name}')
                    inv=np.divide(np.float32(1),s,out=np.zeros_like(s),where=s>0)
                    eq=np.clip(np.rint(b*inv[:,:,None]),-127,127).astype(np.int8)
                    require(np.array_equal(q,eq),f'Q8 mismatch: {name}')
            zero_to(size); require(not f.read(1),'Trailing bytes')
        print('[PASS] Header, tokenizer bytes, all norms, Q8 values/scales and padding',flush=True)
    else: raise ValueError(mode)
    return size


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('mode',choices=['plan','export','verify']); p.add_argument('--model-dir',type=Path,required=True)
    p.add_argument('--out',type=Path); p.add_argument('--rows',type=int,default=256)
    a=p.parse_args(); p.error('--out required') if a.mode!='plan' and a.out is None else None
    run(a.model_dir,a.out,a.mode,a.rows)
