import os,sys,json,time,platform
from pathlib import Path
import tdjson
from connect import Network,parse
root=Path(sys.executable if getattr(sys,'frozen',False) else __file__).resolve().parent
seed=(root/'servers.txt').read_text(encoding='utf8')
tdjson.td_execute(b'{"@type":"setLogVerbosityLevel","new_verbosity_level":0}')
def send(kind,callback=None,**data):
    global counter
    counter+=1
    if callback: callbacks[counter]=(callback,time.monotonic()+(12 if kind=='pingProxy' else 60))
    tdjson.td_send(cid,json.dumps(dict(data,**{'@type':kind,'@extra':counter})).encode())
def receive():
    raw=tdjson.td_receive(0.0)
    return json.loads(raw) if raw else None
callbacks={}
counter=0
cid=tdjson.td_create_client_id()
from PySide6.QtWidgets import *
from PySide6.QtGui import *
from PySide6.QtCore import *
from PySide6.QtSvg import QSvgRenderer
from datetime import datetime
app=QApplication(sys.argv)
app.setStyle('Fusion')
test='--test' in sys.argv
home=Path(os.environ['LOCALAPPDATA'])/'Mitaska'/'DesktopConnect'
home.mkdir(parents=True,exist_ok=True)
if not test:
    try:
        config=json.loads((root/'client.json').read_text())
        assert len(config['hash'])==32 and int(config['id'])>0
    except Exception:
        QMessageBox.critical(None,'Mitaska','Распакуйте архив целиком, включая client.json.')
        sys.exit(1)
net=Network(send,seed,home)
import subprocess,hashlib
from urllib.parse import urlencode
net.mode='Вручную'
profile=home.parent/'DesktopProfile'
binary=root/'Desktop'/'Telegram.exe'
def args(host):
    command=[str(binary),'-workdir',str(profile)]
    if host:
        row=net.rows[host]
        command.extend(['--','tg://proxy?'+urlencode(dict(server=host,port=row['port'],secret=row['type']['secret']))])
    return command
class Connect(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Mitaska Connect')
        self.setMinimumSize(460,490)
        self.resize(510,575)
        self.setStyleSheet('QWidget{background:#121928;color:#eef3ff;font:14px "Segoe UI";}QPushButton{background:#27354e;padding:12px;border-radius:10px}QPushButton:hover{background:#344865}QPushButton:disabled{color:#8291a8}QListWidget{background:#192338;border-radius:10px;border:0;padding:6px}QListWidget::item{padding:8px}QListWidget::item:selected{background:#475cca;border-radius:6px}')
        self.started=False
        self.closing=False
        self.launched=False
        self.checked=False
        l=QVBoxLayout(self);l.setContentsMargins(26,22,26,22);l.setSpacing(12)
        title=QLabel('Mitaska Connect');title.setStyleSheet('font-size:25px;font-weight:700;');l.addWidget(title)
        desc=QLabel('Официальный Telegram Desktop откроется в отдельном окне. Подтвердите прокси в Telegram. Оператор прокси видит ваш IP.')
        desc.setWordWrap(True);desc.setStyleSheet('color:#b4c2d9');l.addWidget(desc)
        self.status=QLabel('Проверяем доступность серверов…');l.addWidget(self.status)
        self.items=QListWidget();l.addWidget(self.items)
        self.best=QPushButton('Открыть с лучшим прокси')
        self.best.setStyleSheet('QPushButton:enabled{background:#5369e8;color:white;font-weight:600}')
        self.best.clicked.connect(lambda:self.launch(min(net.fast,key=net.fast.get) if net.fast else None));l.addWidget(self.best)
        self.pick=QPushButton('Открыть с выбранным прокси')
        self.pick.clicked.connect(lambda:self.launch(self.items.currentItem().data(Qt.UserRole) if self.items.currentItem() else None));l.addWidget(self.pick)
        direct=QPushButton('Открыть Telegram без смены прокси')
        direct.clicked.connect(lambda:self.launch(''));l.addWidget(direct)
        self.refresh()
    def launch(self,host):
        if host is None or test:return
        try:
            if not binary.exists():raise OSError()
            profile.mkdir(parents=True,exist_ok=True)
            subprocess.Popen(args(host),cwd=binary.parent)
        except OSError:
            QMessageBox.warning(self,'Mitaska','Не удалось открыть Telegram. Распакуйте папку целиком.')
            return
        self.launched=True
        if host:
            try:(home/'last').write_text(host)
            except OSError:pass
        self.showMinimized()
    def refresh(self):
        current=self.items.currentItem()
        selected=current.data(Qt.UserRole) if current else ''
        pos=self.items.verticalScrollBar().value()
        self.items.clear()
        for h in sorted(net.fast,key=net.fast.get):
            item=QListWidgetItem(f"{h}:{net.rows[h]['port']}      {net.fast[h][0]} мс")
            item.setData(Qt.UserRole,h);self.items.addItem(item)
            if selected==h:self.items.setCurrentItem(item)
        self.items.verticalScrollBar().setValue(pos)
        self.best.setEnabled(bool(net.fast))
        self.pick.setEnabled(bool(net.fast))
        if self.started:self.status.setText(f'Доступно {len(net.fast)}   ·   База {len(net.rows)}   ·   Источники {len(net.sources)}/6')
    def pump(self):
        for _ in range(100):
            r=receive()
            if not r:break
            cb=callbacks.pop(r.get('@extra'),None)
            if cb:cb[0](r)
            if r['@type']=='updateAuthorizationState':
                s=r['authorization_state']['@type']
                if s=='authorizationStateWaitTdlibParameters':
                    send('setTdlibParameters',self.params,database_directory=str(home/'db'),files_directory=str(home/'files'),api_id=int(config['id']),api_hash=config['hash'],system_language_code='ru',device_model='PC',system_version=platform.release(),application_version='0.3')
                elif s=='authorizationStateClosed':app.quit()
        for key,(cb,deadline) in list(callbacks.items()):
            if time.monotonic()>deadline:
                callbacks.pop(key,None);cb({'@type':'error'})
        if self.started and not self.closing and not self.isMinimized():net.tick()
    def params(self,r):
        if r['@type']=='ok':self.started=True
        else:self.status.setText('Проверка недоступна. Закройте другие окна Mitaska Connect.')
    def closeEvent(self,e):
        e.ignore()
        if not self.closing:
            self.closing=True;self.hide();send('close');QTimer.singleShot(3500,app.quit)
w=Connect();w.show()
if test:
    assert len(net.rows)>=400
    h=next(iter(net.rows))
    net.fast[h]=(100,1000);w.refresh()
    assert w.items.count()==1 and args(h)[-1].startswith('tg://proxy?server=') and len(args(''))==3
    send('getOption',name='version')
    for _ in range(80):
        r=tdjson.td_receive(.1)
        if r and json.loads(r)['@type']=='optionValueString':break
    else:sys.exit(1)
    send('close')
    for _ in range(40):
        r=tdjson.td_receive(.1)
        if r and b'authorizationStateClosed' in r:break
    Path('smoke.ok').write_text('OK')
    sys.exit(0)
send('getOption',name='version')
t=QTimer(w);t.timeout.connect(w.pump);t.start(60)
refresh=QTimer(w);refresh.timeout.connect(w.refresh);refresh.start(800)
sys.exit(app.exec())
