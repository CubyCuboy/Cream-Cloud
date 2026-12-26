"""Verify the same-origin signed feed and check deployed assets (no writes to Firebase)."""
from __future__ import annotations
import argparse, hashlib, json, pathlib, urllib.request
ROOT = pathlib.Path(__file__).resolve().parents[1]
SITE = 'https://creamcloud-516301.web.app'
FILES = ('index.html','catalog.mjs','catalog-key.mjs','site.mjs','site.css','privacidad.html','terminos.html','updates.json')

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('--expect',type=pathlib.Path,default=ROOT/'public'/'updates.json');a=p.parse_args()
    for name in FILES:
        address=SITE+('/' if name=='index.html' else '/'+name)
        request=urllib.request.Request(address,headers={'User-Agent':'CreamCloud release verifier','Cache-Control':'no-cache'})
        with urllib.request.urlopen(request,timeout=30) as response:
            if response.url!=address or response.status!=200: raise ValueError('Unexpected endpoint or response')
            data=response.read(2*1024*1024)
            expected=(a.expect if name=='updates.json' else ROOT/'public'/name).read_bytes()
            if data!=expected: raise ValueError('Deployed file mismatch: '+name)
            if name=='updates.json':
                if 'no-cache' not in response.headers.get('Cache-Control',''):raise ValueError('Manifest cache policy')
                if not response.headers.get('Content-Type','').startswith('application/json'):raise ValueError('Manifest type')
                print('Verified exact manifest SHA256:',hashlib.sha256(data).hexdigest())
            print('Verified deployed',name,len(data))
if __name__=='__main__':main()