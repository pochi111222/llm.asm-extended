#!/usr/bin/env python3
"""Experimental ASMBIN v3 exporter for Gemma 3 270M and 1B IT."""
import argparse
import json
import os
import struct
from pathlib import Path
import numpy as np
from export_weights import (pad64, load_safetensors_header,
                            read_tensor_f32, quantize_matrix_q8_0_row_split)

HEADER = struct.Struct('<4s9I2f4I6Q I I f I')
NORMS = ('input_layernorm', 'self_attn.q_norm', 'self_attn.k_norm',
         'post_attention_layernorm', 'pre_feedforward_layernorm',
         'post_feedforward_layernorm')
PROJS = ('self_attn.q_proj', 'self_attn.k_proj', 'self_attn.v_proj',
         'self_attn.o_proj', 'mlp.gate_proj', 'mlp.up_proj', 'mlp.down_proj')

def export(root, dest, ctx):
    cfg = json.loads((root/'config.json').read_text())
    keys = ('hidden_size','intermediate_size','num_hidden_layers','num_attention_heads',
            'num_key_value_heads','head_dim','vocab_size')
    dims = tuple(cfg[k] for k in keys)
    if dims not in ((640,2048,18,4,1,256,262144),(1152,6912,26,4,1,256,262144)) or cfg['model_type'] != 'gemma3_text':
        raise ValueError('Only Gemma 3 270M and 1B text profiles are supported')
    d,h,n,a,k,hd,v = dims
    if not 1 <= ctx <= cfg['max_position_embeddings']:
        raise ValueError('Invalid context length')
    if cfg.get('layer_types', ['full_attention' if i%6==5 else 'sliding_attention' for i in range(n)]) != ['full_attention' if i%6==5 else 'sliding_attention' for i in range(n)] or cfg.get('sliding_window_pattern',6)!=6 or cfg['sliding_window']!=512 or cfg['rope_theta']!=1000000 or cfg['rope_local_base_freq']!=10000 or cfg['rms_norm_eps']!=1e-6 or cfg['query_pre_attn_scalar'] != 256 or cfg['hidden_activation'] != 'gelu_pytorch_tanh' or cfg.get('attention_bias') or cfg.get('rope_scaling') is not None or cfg.get('attn_logit_softcapping') is not None or cfg.get('final_logit_softcapping') is not None or cfg.get('tie_word_embeddings',True) is not True:
        raise ValueError('Unsupported Gemma configuration')
    st = root/'model.safetensors'
    hdr, base = load_safetensors_header(str(st))
    shapes = {'model.embed_tokens.weight':(v,d), 'model.norm.weight':(d,)}
    for i in range(n):
        p=f'model.layers.{i}.'
        shapes.update({p+s+'.weight':(hd if s in NORMS[1:3] else d,) for s in NORMS})
        shapes.update({p+s+'.weight':shape for s,shape in zip(PROJS,((a*hd,d),(k*hd,d),(k*hd,d),(d,a*hd),(h,d),(h,d),(d,h)))})
    if set(hdr)-{'__metadata__'} != set(shapes):
        raise ValueError('Unexpected tensor inventory')
    for name,shape in shapes.items():
        m=hdr[name]
        if tuple(m['shape']) != shape or m['dtype'] != 'BF16' or m['data_offsets'][1]-m['data_offsets'][0] != 2*int(np.prod(shape)):
            raise ValueError(f'Invalid tensor: {name}')
    tok=(root/'tokenizer.json').read_bytes()
    dest.parent.mkdir(parents=True,exist_ok=True)
    tmp=dest.with_name(dest.name+'.partial')
    if dest.exists(): raise FileExistsError(dest)
    try:
        with st.open('rb') as sf, tmp.open('xb') as out:
            out.write(bytes(128))
            ot=pad64(out); out.write(struct.pack('<Q',len(tok))); out.write(tok)
            oe=pad64(out)
            def matrix(name):
                m,cols=shapes[name]
                start=hdr[name]['data_offsets'][0]
                for row in range(0,m,4096):
                    count=min(4096,m-row)*cols
                    sf.seek(base+start+row*cols*2)
                    raw=sf.read(count*2)
                    if len(raw)!=count*2: raise ValueError('Truncated tensor')
                    x=(np.frombuffer(raw,dtype='<u2').astype(np.uint32)<<16).view(np.float32).reshape(-1,cols)
                    if not np.isfinite(x).all(): raise ValueError('Nonfinite weights')
                    with np.errstate(divide='ignore',invalid='ignore'):
                        out.write(quantize_matrix_q8_0_row_split(x,'fp16'))
            def norm(name):
                x=read_tensor_f32(sf,hdr,base,name)
                if not np.isfinite(x).all(): raise ValueError('Nonfinite norm')
                out.write(x.astype('<f4').tobytes())
            matrix('model.embed_tokens.weight'); print('Embedding exported',flush=True)
            ol=pad64(out); stride=None
            for i in range(n):
                start=pad64(out); p=f'model.layers.{i}.'
                for s in NORMS: norm(p+s+'.weight')
                for s in PROJS: pad64(out); matrix(p+s+'.weight')
                size=pad64(out)-start
                if stride is None: stride=size
                if size!=stride: raise ValueError('Layer stride mismatch')
                print(f'Layer {i+1}/{n}: {size:,} bytes',flush=True)
            of=pad64(out); norm('model.norm.weight'); size=pad64(out)
            out.seek(0)
            out.write(HEADER.pack(b'ASML',3,*dims,ctx,cfg['rms_norm_eps'],cfg['rope_theta'],1,106,0,7,ot,oe,ol,stride,of,size,2,cfg['sliding_window'],cfg['rope_local_base_freq'],6))
        os.rename(tmp,dest)
    except BaseException:
        # Leave partial output for diagnosis; never publish as a complete model.
        raise
    print(f'ASMBIN v3: {size:,} bytes ({size/2**20:.2f} MiB)')
    print(f'Tokenizer={ot} Embedding={oe} Layers={ol} Stride={stride} FinalNorm={of}')
    print('Output:',dest)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--model-dir',type=Path,default=Path('models/gemma-3-270m-it-bf16'))
    p.add_argument('--out',type=Path,default=Path('models/gemma-3-270m-it-q8_0.asmbin'))
    p.add_argument('--max-seq-len',type=int,default=2048)
    args=p.parse_args(); export(args.model_dir,args.out,args.max_seq_len)
