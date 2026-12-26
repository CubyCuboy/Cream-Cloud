"""Ephemeral TEST-only RSA key and exact signed static-feed fixtures."""
import hashlib, json, base64
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa,padding

def new_test_key(bits=3072):
    key=rsa.generate_private_key(public_exponent=65537,key_size=bits)
    der=key.public_key().public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo)
    return key,der,hashlib.sha256(der).hexdigest()

def sign(key, key_id, payload, pss=False):
    pad=padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=padding.PSS.MAX_LENGTH) if pss else padding.PKCS1v15()
    return {'schema':1,'alg':'RS256','keyId':key_id,'payload':base64.b64encode(payload).decode(),
            'signature':base64.b64encode(key.sign(payload,pad,hashes.SHA256())).decode()}

def encode(doc):return json.dumps(doc,ensure_ascii=False,separators=(',',':')).encode('utf-8')

def wiiu_release(version,body='Cambios ☕\nNotas Wii U'):
    name=f'Cream-Cloud-WiiU-{version}.wuhb'
    sample=b'WUHB'+bytes(range(124))
    return {'tag_name':f'wiiu-v{version}','draft':False,'prerelease':False,'body':body,
            'assets':[{'name':name,'size':len(sample),'digest':'sha256:'+hashlib.sha256(sample).hexdigest(),
                       'browser_download_url':f'https://github.com/CubyCuboy/Cream-Cloud/releases/download/wiiu-v{version}/{name}'}]}

def payload(sequence,versions=('9.8.7','0.9.7')):
    return {'schema':1,'sequence':sequence,'publishedAt':1798158006,
            'channels':{'wiiu':[wiiu_release(v) for v in versions],'android':[],'windows':[]}}

def c_string(raw):
    # C literal of exact UTF-8 bytes; use fixed-width octal for non-ASCII.
    if isinstance(raw,str):raw=raw.encode('utf8')
    return '"'+''.join(chr(c) if 32<=c<127 and c not in (34,92) else '\\%03o'%c for c in raw)+'"'

def c_key(der,key_id,prefix='cc_update_key'):
    return f'static const unsigned char {prefix}_spki[]={{'+','.join(map(str,der))+'};\n'+f'static const char {prefix}_id[]="{key_id}";\n'
