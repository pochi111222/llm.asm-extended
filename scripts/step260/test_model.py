#!/usr/bin/env python3
import json, tempfile, struct, hashlib, contextlib, io, unittest
from pathlib import Path
import numpy as np
import export_gemma_v180 as e

# Tiny profiles only for tests; CLI still accepts the three real profiles only.
D3=(64,128,2,4,1,32,64)
D4=(64,128,3,8,4,32,128)

def config(dims,version,nested):
    cfg=dict(zip(e.KEYS,dims)); cfg.update(model_type='gemma3_text',sliding_window=1024 if version==4 else 512,
      rope_theta=1e6,rope_local_base_freq=1e4,rms_norm_eps=1e-6,query_pre_attn_scalar=256,
      hidden_activation='gelu_pytorch_tanh',max_position_embeddings=2048,
      rope_scaling={'factor':8.0,'rope_type':'linear'} if version==4 else None)
    return {'model_type':'gemma3','text_config':cfg} if nested else cfg

def fixture(root,dims,version,nested=False,sparse=False):
    root.mkdir(); (root/'config.json').write_text(json.dumps(config(dims,version,nested)))
    (root/'tokenizer.json').write_text('{"model":{},"added_tokens":[]}')
    tensors=[( ('language_model.' if nested else '')+name,shape) for g in e.groups(dims) for name,shape in g]
    if nested: tensors.append(('vision_tower.synthetic.weight',(32,32)))
    files=[tensors[::2],tensors[1::2]] if nested else [tensors]
    index={}; rng=np.random.default_rng(42)
    for i,ts in enumerate(files):
        filename=f'model-{i+1:05d}-of-{len(files):05d}.safetensors' if nested else 'model.safetensors'
        meta={}; pos=0
        for name,shape in ts:
            n=int(np.prod(shape))*2;meta[name]={'dtype':'BF16','shape':shape,'data_offsets':[pos,pos+n]};pos+=n;index[name]=filename
        hdr=json.dumps(meta).encode();hdr+=b' '*((-len(hdr))%8)
        with (root/filename).open('wb') as f:
            f.write(struct.pack('<Q',len(hdr)));f.write(hdr)
            if sparse: f.truncate(f.tell()+pos)
            else:
                for name,shape in ts:
                    x=rng.normal(size=shape).astype(np.float32);x.flat[::13]=0
                    if x.ndim==2: x[0]=0
                    f.write((x.view(np.uint32)>>16).astype('<u2').tobytes())
    if nested: (root/'model.safetensors.index.json').write_text(json.dumps({'weight_map':index}))

class Tests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(); self.root=Path(self.temp.name);self.original=e.PROFILES.copy()
        e.PROFILES.update({D3:3,D4:4})
    def tearDown(self): e.PROFILES.clear();e.PROFILES.update(self.original);self.temp.cleanup()
    def make(self,version=4):
        root=self.root/'src';fixture(root,D4 if version==4 else D3,version,version==4);return root
    def test_v3_v4_export_and_chunk_independence(self):
        for version in (3,4):
            root=self.root/str(version);fixture(root,D4 if version==4 else D3,version,version==4)
            a=root/'a';b=root/'b';e.run(root,a,'export',1);e.run(root,b,'export',17)
            self.assertEqual(a.read_bytes(),b.read_bytes());e.run(root,a,'verify',13)
            h=e.HEADER.unpack(a.read_bytes()[:128]);self.assertEqual(h[1],version);self.assertEqual(h[16],192 if version==4 else 128)
            if version==4:self.assertEqual(a.read_bytes()[128:192],struct.pack('<f',8)+bytes(60))
    def test_v3_legacy_byte_match(self):
        root=self.make(3); new=root/'new'; old=root/'old'
        # Only bypass the old production dimensions guard to permit a tiny fixture.
        # The original v3 layout and quantization code remain untouched.
        code=Path(__file__).with_name('export_gemma_weights_v170.py').read_text()
        needle='((640,2048,18,4,1,256,262144),(1152,6912,26,4,1,256,262144))'
        self.assertEqual(code.count(needle),1)
        ns={'__name__':'legacy_fixture'}
        exec(compile(code.replace(needle,repr((D3,))), 'legacy_fixture','exec'),ns)
        ns['export'](root,old,2048);e.run(root,new,'export',7)
        self.assertEqual(old.read_bytes(),new.read_bytes())
    def test_corruption_rejected(self):
        root=self.make();a=root/'a';e.run(root,a,'export'); data=bytearray(a.read_bytes());offset=e.HEADER.unpack(data[:128])[17];data[offset+33]^=1;a.write_bytes(data)
        with self.assertRaises(ValueError):e.run(root,a,'verify')
    def test_missing_shard(self):
        root=self.make();next(root.glob('*.safetensors')).unlink()
        with self.assertRaises(FileNotFoundError):e.run(root,None,'plan')
    def test_index_mismatch(self):
        root=self.make();p=root/'model.safetensors.index.json';x=json.loads(p.read_text());m=x['weight_map'];m[next(iter(m))]='wrong.safetensors';p.write_text(json.dumps(x))
        with self.assertRaises((FileNotFoundError,ValueError)):e.run(root,None,'plan')
    def test_truncated(self):
        root=self.make();p=next(root.glob('*.safetensors'));p.write_bytes(p.read_bytes()[:-1])
        with self.assertRaises(ValueError):e.run(root,None,'plan')
    def test_4b_diff_config_defaults(self):
        # Reconstructed minimal config from the public 4.50-format schema.
        root=self.root/'diff';root.mkdir();p=root/'config.json'
        dims=(2560,10240,34,8,4,256,262208)
        x={'model_type':'gemma3','transformers_version':'4.50.0.dev0',
           'text_config':{'model_type':'gemma3_text','hidden_size':2560,
                          'intermediate_size':10240,'num_hidden_layers':34,
                          'rope_scaling':{'factor':8.0,'rope_type':'linear'},'sliding_window':1024}}
        p.write_text(json.dumps(x));original=p.read_bytes()
        self.assertEqual(e.profile(root),(dims,4,True))
        self.assertEqual(p.read_bytes(),original)
        # Expanded and compact representations must produce the same profile.
        expanded=config(dims,4,True);p.write_text(json.dumps(expanded))
        self.assertEqual(e.profile(root),(dims,4,True))
        # Never repair explicit incompatible values or unknown schema versions.
        for key,value in [('num_attention_heads',4),('num_key_value_heads',1),
                          ('head_dim',None),('vocab_size',262144),
                          ('rope_theta',10000),('query_pre_attn_scalar',128),
                          ('attention_bias',True),('sliding_window',512),
                          ('rope_scaling',None)]:
            with self.subTest(key=key):
                bad={**x,'text_config':{**x['text_config'],key:value}}
                p.write_text(json.dumps(bad))
                with self.assertRaises(ValueError):e.profile(root)
        p.write_text(json.dumps({**x,'transformers_version':'9.0.0'}))
        with self.assertRaises(ValueError):e.profile(root)
    def test_bad_scaling(self):
        root=self.make();p=root/'config.json';x=json.loads(p.read_text());x['text_config']['rope_scaling']['factor']=2;p.write_text(json.dumps(x))
        with self.assertRaises(ValueError):e.run(root,None,'plan')
    def test_no_overwrite(self):
        root=self.make();a=root/'a';a.write_bytes(b'keep')
        with self.assertRaises(FileExistsError):e.run(root,a,'export')
        self.assertEqual(a.read_bytes(),b'keep')
    def test_full_4b_metadata_only(self):
        dims=(2560,10240,34,8,4,256,262208);root=self.root/'full';fixture(root,dims,4,True,True)
        s,_,sec,offs,h=e.metadata(root);self.assertEqual(len(offs),444);self.assertEqual(s.skipped,1);self.assertLess(sec[-1],2**32)
        print('Full-dimension sparse fixture:',sec,'tensors=',len(offs))
    def test_nonfinite_no_final(self):
        root=self.make();src,*_=e.metadata(root);p,offset,shape=src.tensors['model.embed_tokens.weight']
        with p.open('r+b') as f:f.seek(offset);f.write(struct.pack('<H',0x7f80))
        a=root/'a'
        with self.assertRaises(ValueError):e.run(root,a,'export')
        self.assertFalse(a.exists());self.assertTrue((root/'a.partial').exists())
    def test_real_v3_layout_reference(self):
        for dims in ((640,2048,18,4,1,256,262144),(1152,6912,26,4,1,256,262144)):
            root=self.root/str(dims[0]);fixture(root,dims,3,False,True)
            _,tok,sec,_,head=e.metadata(root)
            d,h,n,a,k,hd,v=dims
            off=e.aligned(128+8+len(tok));layers=off+v*(d+d//16)
            stride=(4*(4*d+2*hd)+63)&~63
            for r,c in ((1024,d),(256,d),(256,d),(d,1024),(h,d),(h,d),(d,h)):
                stride=(stride+63)&~63;stride+=r*(c+c//16)
            stride=(stride+63)&~63;final=layers+n*stride;size=final+((d*4+63)&~63)
            self.assertEqual(sec,(128,off,layers,stride,final,size));self.assertEqual(len(head),128)

if __name__=='__main__': unittest.main(verbosity=2)
