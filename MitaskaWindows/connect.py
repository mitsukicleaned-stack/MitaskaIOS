import re, ipaddress, html, time, json, random, threading, urllib.request, queue
from pathlib import Path
FEEDS = [
'https://raw.githubusercontent.com/tgmtproxy/telegram-mtproto-proxy-list/main/proxies.txt',
'https://iwizard7.github.io/MTProxy_list/stable.txt',
'https://raw.githubusercontent.com/shablin/mtproto-proxy/main/data/valid_proxy.txt',
'https://raw.githubusercontent.com/kort0881/telegram-proxy-collector/main/verified/proxy_links_tme_clean.txt',
'https://t.me/s/ProxyMTProto','https://t.me/s/MTP_roto']
LINK = re.compile(r'(?:https://t\.me/|tg://)proxy\?server=([0-9.]{7,15})&port=(443|80|8443|8880|2053|2083|2087|2096)&secret=([a-fA-F0-9]{32}|dd[a-fA-F0-9]{32}|ee[a-fA-F0-9]{32}(?:[a-fA-F0-9]{2}){1,128})(?=[\s"<>#&\x27]|$)')
def parse(body):
    out={}
    for host,port,key in LINK.findall(html.unescape(body)):
        try: ip=ipaddress.IPv4Address(host)
        except ValueError: continue
        if ip.is_global and not ip.is_multicast and not ip.is_reserved:
            out.setdefault(host,{'@type':'proxy','server':host,'port':int(port),'type':{'@type':'proxyTypeMtproto','secret':key.lower()}})
    return out

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self,*args): return None

class Network:
    def __init__(self,send,seed,home):
        self.send=send
        self.home=home
        self.rows=parse(seed)
        self.fast={}
        self.failed={}
        self.pending=set()
        self.ready=False
        self.active=''
        self.mode='Авто'
        self.switching=False
        self.changed=time.monotonic()
        self.next=0
        self.sync=0
        self.q=queue.Queue()
        self.sources=set()
        try: self.last=(home/'last').read_text().strip()
        except OSError: self.last=''
        self.order=list(self.rows)
        tail=self.order[2:]
        random.shuffle(tail)
        self.order=self.order[:2]+tail
        if self.last in self.order:
            self.order.remove(self.last)
            self.order.insert(0,self.last)
    def download(self,url):
        try:
            with urllib.request.build_opener(NoRedirect).open(url,timeout=7) as f:
                rows=parse(f.read(524288).decode('utf8','replace'))
            if rows:self.q.put((url,rows))
        except Exception: pass
    def apply(self,host):
        if self.switching:return
        self.switching=True
        def done(r):
            self.switching=False
            if r['@type']=='error':
                self.fast.pop(host,None)
                self.failed[host]=time.monotonic()+300
                return
            self.active=host
            self.changed=time.monotonic()
            if host:
                try:(self.home/'last').write_text(host)
                except OSError:pass
        if host:self.send('addProxy',done,proxy=self.rows[host],enable=True,comment='Mitaska')
        else:self.send('disableProxy',done)
    def tick(self):
        if self.mode=='Прямое':return
        t=time.monotonic()
        if t>=self.sync:
            self.sync=t+900
            self.sources.clear()
            for url in FEEDS:threading.Thread(target=self.download,args=(url,),daemon=True).start()
        while not self.q.empty():
            url,rows=self.q.get_nowait()
            self.sources.add(url)
            for h,p in rows.items():
                if h not in self.rows and len(self.rows)<1200:
                    self.rows[h]=p
                    self.order.append(h)
        for h,(_,until) in list(self.fast.items()):
            if until<t:self.fast.pop(h)
        if self.mode=='Авто' and not self.switching:
            if self.active and not self.ready and t-self.changed>18:
                self.failed[self.active]=t+300
                self.fast.pop(self.active,None)
                self.active=''
            if self.fast:
                h=min(self.fast,key=self.fast.get)
                if not self.active or (self.ready and t-self.changed>60 and self.fast.get(self.active,(0,))[0]>self.fast[h][0]+80):
                    self.apply(h)
        if t<self.next:return
        self.next=t+(25 if len(self.fast)>=4 else 2)
        for _ in range(len(self.order)):
            if len(self.pending)>=4:break
            h=self.order.pop(0)
            self.order.append(h)
            if h in self.pending or h in self.fast or self.failed.get(h,0)>t:continue
            self.pending.add(h)
            def ping(r,host=h):
                self.pending.discard(host)
                now=time.monotonic()
                if r['@type']=='seconds' and r['seconds']>=0:
                    self.fast[host]=(round(r['seconds']*1000),now+240)
                else:self.failed[host]=now+300
            self.send('pingProxy',ping,proxy=self.rows[h])
