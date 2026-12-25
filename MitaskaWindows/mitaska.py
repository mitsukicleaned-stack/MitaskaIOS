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
home=Path(os.environ['LOCALAPPDATA'])/'Mitaska'/'Preview'
home.mkdir(parents=True,exist_ok=True)
if not test:
    try:
        config=json.loads((root/'client.json').read_text())
        assert len(config['hash'])==32 and int(config['id'])>0
    except Exception:
        QMessageBox.critical(None,'Mitaska','Распакуйте архив целиком, включая client.json.')
        sys.exit(1)
net=Network(send,seed,home)
fields={'PhoneNumber':('Номер телефона с кодом страны','setAuthenticationPhoneNumber','phone_number'),'Code':('Код подтверждения Telegram','checkAuthenticationCode','code'),'Password':('Облачный пароль Telegram','checkAuthenticationPassword','password'),'EmailAddress':('Электронная почта','setAuthenticationEmailAddress','email_address'),'EmailCode':('Код из письма','checkAuthenticationEmailCode','code')}
paths={'moon':'M21 13A9 9 0 1 1 11 3A7 7 0 0 0 21 13Z','sun':'M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.5 1.5M17.5 17.5L19 19M5 19l1.5-1.5M17.5 6.5L19 5M17 12a5 5 0 1 1-10 0a5 5 0 1 1 10 0','send':'M3 4l18 8-18 8 3-8zM6 12h14','search':'M17 10a7 7 0 1 1-14 0a7 7 0 1 1 14 0M15 15l6 6','exit':'M10 4H4v16h6m-1-8h12m-5-5 5 5-5 5','shield':'M12 2l8 3v6q0 7-8 11-8-4-8-11V5zM8 12l3 3 5-6','mark':'M4 18V6l8 9 8-9v12'}
def icon(kind,color='#ffffff',size=20,logo=False):
    bg='<rect width="24" height="24" rx="7" fill="#5265ec"/>' if logo else ''
    svg=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">{bg}<path d="{paths[kind]}" stroke="{color}" fill="none" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"/></svg>'
    p=QPixmap(size*2,size*2);p.fill(Qt.transparent)
    paint=QPainter(p);QSvgRenderer(svg.encode()).render(paint);paint.end()
    p.setDevicePixelRatio(2)
    return p
app.setWindowIcon(QIcon(icon('mark',size=64,logo=True)))
def label(text='',name=''):
    x=QLabel();x.setTextFormat(Qt.PlainText);x.setText(text);x.setObjectName(name)
    return x
def box(vertical=False,name='',margin=0,gap=8):
    x=QFrame();x.setObjectName(name)
    layout=(QVBoxLayout if vertical else QHBoxLayout)(x)
    layout.setContentsMargins(*((margin,)*4 if isinstance(margin,int) else margin));layout.setSpacing(gap)
    return x,layout
def button(text,fn,kind='',tip='',name='btn'):
    x=QPushButton(text);x.setObjectName(name);x.setCursor(Qt.PointingHandCursor)
    if kind:
        x.setIcon(QIcon(icon(kind,'white' if name=='primary' else '#8391ae')))
        x.setIconSize(QSize(20,20))
    if tip:x.setToolTip(tip)
    x.clicked.connect(lambda:fn())
    return x
def describe(m):
    c=(m or {}).get('content',{})
    if c.get('@type')=='messageText':return c['text']['text']
    media={'messageVoiceNote':'Голосовое сообщение','messageVideo':'Видео','messagePhoto':'Фото','messageSticker':'Стикер','messageAnimation':'GIF','messageAudio':'Аудио','messageDocument':'Документ','messageVideoNote':'Видеосообщение','messagePoll':'Опрос','messageCall':'Звонок'}
    return media.get(c.get('@type'),'Вложение')+(' · '+c['caption']['text'] if c.get('caption',{}).get('text') else '') if c else ''
def clock(m):
    dt=datetime.fromtimestamp(m['date'])
    return dt.strftime('%H:%M' if dt.date()==datetime.now().date() else '%d.%m')
def avatar(name,key,size,path=''):
    x=label();x.setFixedSize(size,size)
    pix=QPixmap(size*2,size*2);pix.fill(Qt.transparent)
    p=QPainter(pix);p.setRenderHint(QPainter.Antialiasing);p.setRenderHint(QPainter.SmoothPixmapTransform)
    p.scale(2,2);shape=QPainterPath();shape.addEllipse(0,0,size,size);p.setClipPath(shape)
    photo=QPixmap(path) if path else QPixmap()
    if photo.isNull():
        p.fillRect(0,0,size,size,QColor(['#5266df','#108d86','#c16449','#9271ca','#2780b4','#d05b82'][abs(key)%6]))
        f=QFont('Segoe UI');f.setBold(True);f.setPixelSize(size//3);p.setFont(f);p.setPen(Qt.white)
        p.drawText(QRect(0,0,size,size),Qt.AlignCenter,''.join(s[0] for s in name.split()[:2]).upper() or '?')
    else:p.drawPixmap(QRect(0,0,size,size),photo)
    p.end();pix.setDevicePixelRatio(2);x.setPixmap(pix)
    return x
class Window(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Mitaska  •  Windows 0.2')
        self.resize(1130,730);self.setMinimumSize(840,550)
        self.dark=not (home/'light').exists()
        self.auth='';self.selected=0;self.dialogs={};self.order=[];self.messages={};self.users={};self.photos={};self.requested=set();self.drafts={}
        self.closing=False;self.start=False;self.dirty=False
        self.reflow=QTimer(self)
        self.reflow.setSingleShot(True)
        self.reflow.timeout.connect(self.draw)
        self.theme()
        self.statusBar().setSizeGripEnabled(False);self.statusBar().hide()
        self.login('authorizationStateWaitPhoneNumber' if test else 'starting')
    def theme(self):
        bg,panel,ink,muted,border,field,chosen,incoming,outgoing=('#101622','#171f30','#edf2ff','#9caec9','#2a3448','#222d41','#303e69','#202b40','#465bc5') if self.dark else ('#edf2fa','#ffffff','#18243e','#667692','#e2e8f3','#f2f5fa','#e4eaff','#ffffff','#d8e4ff')
        self.muted=muted
        app.setStyleSheet(f"""
        QWidget {{font: 14px "Segoe UI";color:{ink};background:transparent;border:none}}
        QMainWindow,QDialog,#canvas {{background:{bg}}}
        #panel,#card,#header,#compose {{background:{panel}}}
        #card,#compose {{border-radius:18px}}
        #header {{border-bottom:1px solid {border}}}
        #selected {{background:{chosen};border-radius:13px}}
        #brand {{font-size:23px;font-weight:700}}
        #title {{font-size:15px;font-weight:600}}
        #sub,#stamp {{font-size:12px;color:{muted}}}
        #badge {{background:#576bed;color:white;border-radius:10px;font-size:12px;font-weight:600;padding:2px 6px}}
        #out,#in {{border-radius:15px;background:{incoming}}}
        #out {{background:{outgoing}}}
        #out #stamp {{color:{'#d5dcff' if self.dark else '#58729e'}}}
        #sender {{color:{'#97baff' if self.dark else '#405dc7'};font-weight:600;font-size:13px}}
        #day {{background:{field};color:{muted};padding:5px 14px;border-radius:12px;font-size:12px}}
        QPushButton {{background:{field};border-radius:10px;padding:8px;font-weight:600}}
        QPushButton:hover {{background:{chosen}}}
        #primary {{background:#5368ed;color:white;border-radius:12px;padding:10px 14px}}
        #primary:hover {{background:#4558cf}}
        QLineEdit {{background:{field};border-radius:12px;padding:10px 14px;selection-background-color:#5870ee}}
        #editor {{background:transparent}}
        QListWidget::item:hover {{background:{field};border-radius:12px}}
        QListWidget::item:selected {{background:{chosen};border-radius:12px}}
        QScrollBar:vertical {{background:transparent;width:7px}}
        QScrollBar::handle:vertical {{background:{border};border-radius:3px;min-height:40px}}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {{height:0}}
        QToolTip,QMenu {{background:{panel};color:{ink};padding:6px}}
        """)
    def toggle(self):
        self.dark=not self.dark
        if not test:
            if self.dark:(home/'light').unlink(missing_ok=True)
            else:(home/'light').touch()
        self.theme()
        self.themebtn.setIcon(QIcon(icon('sun' if self.dark else 'moon','#8391ae')))
    def brand(self,l):
        logo=label();logo.setPixmap(icon('mark',size=35,logo=True));l.addWidget(logo);l.addWidget(label('Mitaska','brand'));l.addStretch()
        self.themebtn=button('',self.toggle,'sun' if self.dark else 'moon','Сменить тему')
        l.addWidget(self.themebtn)
    def err(self,r):
        if r.get('@type')=='error':
            self.statusBar().show();self.statusBar().showMessage(r.get('message','Ошибка')[:140],9000)
            QTimer.singleShot(9100,lambda:self.statusBar().hide())
    def login(self,s):
        self.auth=s
        if s=='authorizationStateClosed':
            app.quit();return
        if s=='authorizationStateWaitTdlibParameters':
            send('setTdlibParameters',self.err,database_directory=str(home/'db'),files_directory=str(home/'files'),use_file_database=True,use_message_database=True,use_chat_info_database=True,api_id=int(config['id']),api_hash=config['hash'],system_language_code='ru',device_model='PC',system_version=platform.release(),application_version='0.2')
            return
        if s=='authorizationStateReady':
            self.start=True;self.selected=0;self.chats();return
        body,l=box(True,'canvas');self.setCentralWidget(body)
        card,c=box(True,'card',34,16);card.setFixedWidth(425);l.addWidget(card,0,Qt.AlignCenter)
        row,h=box();self.brand(h);c.addWidget(row);c.addSpacing(14)
        k=s.removeprefix('authorizationStateWait')
        if k in fields:
            self.start=True
            prompt,method,key=fields[k]
            c.addWidget(label(prompt,'title'))
            edit=QLineEdit();c.addWidget(edit)
            if k in ('Password','Code','EmailCode'):edit.setEchoMode(QLineEdit.Password)
            if k=='PhoneNumber':edit.setPlaceholderText('+7 000 000 00 00')
            def submit():
                value=edit.text()
                if not value or test:return
                if k=='EmailCode':value={'@type':'emailAddressAuthenticationCode','code':value}
                send(method,self.err,**{key:value})
            edit.returnPressed.connect(submit)
            c.addWidget(button('Продолжить',submit,name='primary'));edit.setFocus()
        else:c.addWidget(label('Запуск…' if s=='starting' else s,'sub'))
        c.addWidget(button('Mitaska Connect',self.network,'shield'))
        tip=label('Неофициальный клиент Telegram на TDLib. Операторы публичных прокси видят ваш IP.','sub');tip.setWordWrap(True);c.addWidget(tip)
    def chats(self):
        body,l=box(False,'canvas',0,1);self.setCentralWidget(body)
        side,a=box(True,'panel',(12,17,12,13),10);side.setFixedWidth(335);l.addWidget(side)
        top,t=box(False,'',(7,0,4,4));self.brand(t);a.addWidget(top)
        self.search=QLineEdit();self.search.setPlaceholderText('Поиск по чатам')
        self.search.addAction(QIcon(icon('search',self.muted)),QLineEdit.LeadingPosition)
        self.search.setClearButtonEnabled(True);self.search.textChanged.connect(self.render_rows)
        a.addWidget(self.search)
        self.list=QListWidget();self.list.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
        self.list.setVerticalScrollMode(QAbstractItemView.ScrollPerPixel)
        self.list.itemClicked.connect(lambda i:self.choose(i.data(Qt.UserRole)))
        self.list.itemActivated.connect(lambda i:self.choose(i.data(Qt.UserRole)))
        a.addWidget(self.list,1)
        row,r=box();a.addWidget(row)
        self.connectBtn=button('Mitaska Connect',self.network,'shield')
        r.addWidget(self.connectBtn,1);r.addWidget(button('',self.logout,'exit','Выйти из аккаунта'))
        self.main,b=box(True,'canvas',0,0);l.addWidget(self.main,1)
        self.header,self.h=box(False,'header',(24,12,20,12),12);b.addWidget(self.header)
        self.scroll=QScrollArea();self.scroll.setWidgetResizable(True);self.scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
        b.addWidget(self.scroll,1)
        footer,f=box(False,'',(18,8,18,16));b.addWidget(footer)
        self.comp,k=box(False,'compose',8);f.addWidget(self.comp)
        self.edit=QLineEdit();self.edit.setObjectName('editor');self.edit.setPlaceholderText('Сообщение…');self.edit.returnPressed.connect(self.post)
        k.addWidget(self.edit,1);k.addWidget(button('',self.post,'send','Отправить · Enter','primary'))
        self.header.hide();self.comp.hide()
        self.scroll.setWidget(label('Выберите чат слева','title'));self.scroll.widget().setAlignment(Qt.AlignCenter)
        self.load()
    def logout(self):
        if not test and QMessageBox.question(self,'Mitaska','Выйти из аккаунта на этом компьютере?')==QMessageBox.Yes:send('logOut',self.err)
    def load(self):
        if test or self.auth!='authorizationStateReady':return
        def got(r):
            if 'chat_ids' in r:
                self.order=r['chat_ids'];self.dirty=True
            else:self.err(r)
        send('getChats',got,chat_list={'@type':'chatListMain'},limit=100)
    def face(self,i,size):
        d=self.dialogs.get(i,{})
        file=((d.get('photo') or {}).get('small') or {})
        key=file.get('id',0)
        path=self.photos.get(key) or file.get('local',{}).get('path','')
        if key and not path and key not in self.requested and not test:
            self.requested.add(key)
            send('downloadFile',self.file,file_id=key,priority=1,offset=0,limit=0,synchronous=False)
        return avatar(d.get('title','?'),i,size,path)
    def file(self,r):
        if r.get('id') in self.requested and r.get('local',{}).get('is_downloading_completed'):
            self.photos[r['id']]=r['local']['path'];self.dirty=True
            if self.selected and self.auth=='authorizationStateReady':self.heading()
    def render_rows(self,*args):
        if self.auth!='authorizationStateReady':return
        self.dirty=False
        scroll=self.list.verticalScrollBar().value()
        self.list.clear()
        for i in self.order:
            d=self.dialogs.get(i,{})
            name=d.get('title','…')
            if self.search.text().casefold() not in name.casefold():continue
            m=d.get('last_message') or {}
            item=QListWidgetItem();item.setData(Qt.UserRole,i);item.setSizeHint(QSize(280,74));self.list.addItem(item)
            row,h=box(False,'selected' if self.selected==i else '',(9,7,10,7),10)
            row.setAttribute(Qt.WA_TransparentForMouseEvents)
            h.addWidget(self.face(i,46))
            col,v=box(True,'',0,4);h.addWidget(col,1)
            for j,(text,right) in enumerate([(name,clock(m) if m else ''),(('Вы · ' if m.get('is_outgoing') else '')+describe(m),str(d.get('unread_count') or ''))]):
                line,r=box();v.addWidget(line)
                x=label('','sub' if j else 'title');x.ensurePolished();x.setText(x.fontMetrics().elidedText(text.replace('\n',' '),Qt.ElideRight,161 if right else 209))
                r.addWidget(x,1)
                if right:r.addWidget(label(right,'badge' if j else 'stamp'))
            self.list.setItemWidget(item,row)
        self.list.verticalScrollBar().setValue(scroll)
    def heading(self):
        while self.h.count():
            x=self.h.takeAt(0).widget()
            if x:x.deleteLater()
        d=self.dialogs.get(self.selected,{})
        self.h.addWidget(self.face(self.selected,43))
        col,v=box(True,'',0,1)
        x=label(d.get('title','Чат'),'title');x.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Preferred)
        v.addWidget(x)
        kind=d.get('type',{})
        v.addWidget(label('Канал' if kind.get('is_channel') else ('Группа' if 'Group' in kind.get('@type','') else 'Личный чат'),'sub'))
        self.h.addWidget(col,1)
        self.indicator=label('','sub');self.h.addWidget(self.indicator);self.status()
    def choose(self,i):
        if self.selected==i:return
        if self.selected:
            self.drafts[self.selected]=self.edit.text()
            if not test:send('closeChat',chat_id=self.selected)
        self.selected=i;self.messages.clear();self.dirty=True
        self.header.show();self.comp.show();self.heading()
        self.edit.setText(self.drafts.get(i,''));self.edit.setFocus()
        self.draw(True)
        if not test:
            send('openChat',chat_id=i);self.fetch(i)
    def fetch(self,i):
        def got(r):
            if self.selected!=i or self.auth!='authorizationStateReady':return
            if 'messages' not in r:return self.err(r)
            for m in r['messages']:self.messages[m['id']]=m
            self.draw(True)
        send('getChatHistory',got,chat_id=i,from_message_id=0,offset=0,limit=50,only_local=False)
    def draw(self,bottom=False):
        if not self.selected or self.auth!='authorizationStateReady':return
        bar=self.scroll.verticalScrollBar();pos=bar.value();follow=bottom or pos>=bar.maximum()-24
        page,l=box(True,'canvas',(22,16,22,12),8);l.addStretch()
        day=None
        for mid in sorted(self.messages)[-100:]:
            m=self.messages[mid];out=m['is_outgoing']
            dt=datetime.fromtimestamp(m['date']).date()
            if dt!=day:
                day=dt;l.addWidget(label('Сегодня' if dt==datetime.now().date() else dt.strftime('%d.%m.%Y'),'day'),0,Qt.AlignHCenter)
            row,h=box();l.addWidget(row)
            bubble,v=box(True,'out' if out else 'in',(14,9,14,7),3)
            limit=max(250,min(548,int((self.width()-380)*.74)))
            bubble.setMaximumWidth(limit)
            sender=m.get('sender_id',{})
            if not out and 'Group' in self.dialogs.get(self.selected,{}).get('type',{}).get('@type',''):
                name=self.users.get(sender.get('user_id')) or self.dialogs.get(sender.get('chat_id'),{}).get('title','Участник')
                v.addWidget(label(name,'sender'))
            text=label(describe(m));text.setTextInteractionFlags(Qt.TextSelectableByMouse|Qt.TextSelectableByKeyboard)
            text.setWordWrap(True)
            text.ensurePolished()
            width=min(limit-28,max(75,max((text.fontMetrics().horizontalAdvance(part) for part in text.text().splitlines()),default=75)+15))
            text.setFixedWidth(width)
            v.addWidget(text)
            stamp=datetime.fromtimestamp(m['date']).strftime('%H:%M')
            state=m.get('sending_state',{}).get('@type','')
            if state:stamp+='   '+('Ошибка' if state.endswith('Failed') else '…')
            v.addWidget(label(stamp,'stamp'),0,Qt.AlignRight)
            if out:h.addStretch()
            h.addWidget(bubble)
            if not out:h.addStretch()
        l.setSizeConstraint(QLayout.SetMinAndMaxSize)
        self.scroll.setWidget(page)
        QTimer.singleShot(0,lambda:bar.setValue(bar.maximum() if follow else pos) if self.auth=='authorizationStateReady' else None)
    def post(self):
        i=self.selected;body=self.edit.text().strip()
        if test or not i or not body:return
        self.edit.clear()
        def done(r):
            if r['@type']=='error':
                self.err(r)
                if self.auth=='authorizationStateReady' and self.selected==i and not self.edit.text():self.edit.setText(body)
            elif self.selected==i:self.fetch(i)
        send('sendMessage',done,chat_id=i,input_message_content={'@type':'inputMessageText','text':{'@type':'formattedText','text':body,'entities':[]}})
    def network(self):
        d=QDialog(self);d.setWindowTitle('Mitaska Connect');d.resize(480,410)
        l=QVBoxLayout(d);l.setContentsMargins(22,22,22,22)
        l.addWidget(label('Mitaska Connect','brand'))
        stat=label();l.addWidget(stat)
        count=label('','sub');l.addWidget(count)
        options=QListWidget();l.addWidget(options)
        row,h=box();l.addWidget(row)
        def refresh():
            stat.setText(('Подключено' if net.ready else 'Соединение…')+'  ·  '+net.mode+'  '+net.active)
            count.setText(f'В базе {len(net.rows)}    Ответили {len(net.fast)}    Источники {len(net.sources)}/6')
            selected=options.currentItem().data(Qt.UserRole) if options.currentItem() else ''
            pos=options.verticalScrollBar().value();options.clear()
            for host in sorted(net.fast,key=net.fast.get):
                x=QListWidgetItem(f"   {host}:{net.rows[host]['port']}       {net.fast[host][0]} мс")
                x.setSizeHint(QSize(300,36));x.setData(Qt.UserRole,host);options.addItem(x)
                if host==selected:options.setCurrentItem(x)
            options.verticalScrollBar().setValue(pos)
        def change(mode):
            if net.switching:return
            if mode=='Вручную':
                if not options.currentItem():return
                net.apply(options.currentItem().data(Qt.UserRole))
            elif mode=='Прямое':net.apply('')
            net.mode=mode;d.accept()
        for mode in ('Авто','Вручную','Прямое'):h.addWidget(button(mode,lambda m=mode:change(m),name='primary' if net.mode==mode else 'btn'))
        timer=QTimer(d);timer.timeout.connect(refresh);timer.start(1000);refresh();d.exec();timer.stop();d.deleteLater()
    def status(self):
        if self.auth=='authorizationStateReady' and self.selected:
            self.indicator.setText('●  Подключено' if net.ready else '●  Соединение…')
            self.indicator.setStyleSheet('color:#28b690' if net.ready else 'color:#d99848')
    def td_event(self,r):
        typ=r['@type'];cb=callbacks.pop(r.get('@extra'),None)
        if cb:cb[0](r)
        if typ=='updateAuthorizationState':self.login(r['authorization_state']['@type'])
        elif typ=='updateConnectionState':
            if net.ready:net.changed=time.monotonic()
            net.ready=r['state']['@type']=='connectionStateReady';self.status()
        elif typ=='updateFile':self.file(r['file'])
        elif typ=='updateUser':
            user=r['user'];self.users[user['id']]=(user.get('first_name','')+' '+user.get('last_name','')).strip()
        elif typ=='updateNewChat':
            self.dialogs[r['chat']['id']]=r['chat'];self.dirty=True
        elif typ in ('updateChatTitle','updateChatLastMessage','updateChatReadInbox','updateChatPhoto'):
            i=r['chat_id'];d=self.dialogs.setdefault(i,{})
            for k in ('title','last_message','unread_count','photo'):
                if k in r:d[k]=r[k]
            self.dirty=True
        elif self.auth=='authorizationStateReady' and self.selected:
            if typ in ('updateNewMessage','updateMessageSendSucceeded','updateMessageSendFailed') and self.selected==r['message']['chat_id']:
                self.messages.pop(r.get('old_message_id'),None)
                self.messages[r['message']['id']]=r['message'];self.draw()
            elif typ=='updateDeleteMessages' and r['chat_id']==self.selected:
                for i in r['message_ids']:self.messages.pop(i,None)
                self.draw()
            elif typ=='updateMessageContent' and r['chat_id']==self.selected and r['message_id'] in self.messages:
                self.messages[r['message_id']]['content']=r['new_content'];self.draw()
    def pump(self):
        for _ in range(100):
            r=receive()
            if not r:break
            self.td_event(r)
        for key,(cb,deadline) in list(callbacks.items()):
            if time.monotonic()>deadline:
                callbacks.pop(key,None);cb({'@type':'error','message':'Нет ответа. Проверьте соединение.'})
        if self.start and not self.closing:net.tick()
    def resizeEvent(self,e):
        super().resizeEvent(e)
        if hasattr(self,'reflow') and self.selected:self.reflow.start(160)
    def closeEvent(self,e):
        if test:return
        e.ignore()
        if not self.closing:
            self.closing=True;self.hide();send('close');QTimer.singleShot(4000,app.quit)
def every(ms,fn):
    t=QTimer(w);t.timeout.connect(fn);t.start(ms)
w=Window()
w.show()
if test:
    def fail(*args):
        import traceback
        Path('failure.log').write_text(''.join(traceback.format_exception(*args)),encoding='utf8')
        os._exit(1)
    sys.excepthook=fail
    assert len(parse(seed))>=400
    send('getOption',name='version')
    for _ in range(100):
        x=tdjson.td_receive(.1)
        if x and json.loads(x).get('@type')=='optionValueString':break
    else:raise RuntimeError('TDLib')
    icon('mark',size=128,logo=True).save('mitaska.ico','ICO')
    def snap(name):
        for _ in range(5):app.processEvents()
        assert w.grab().save(name+'.png')
    snap('login')
    w.login('authorizationStateReady');net.ready=True
    def msg(i,s,out=False):
        return dict(id=i,chat_id=1,date=int(time.time())-(9-i)*60,is_outgoing=out,content={'@type':'messageText','text':{'text':s}})
    for i,(name,last) in enumerate([('Алиса Левина','Увидимся на набережной!'),('Дизайн • студия','Новые макеты уже в папке'),('Илья Ветров','Как прошла тренировка?'),('Саша Ким','Спасибо за фотографии'),('Планы на выходные','В воскресенье в 10'),('Даша Ли','До завтра!'),('Баскетбол','Кто сегодня на площадке?'),('Избранное','Список книг')],1):
        w.dialogs[i]=dict(title=name,unread_count=i if i in (2,5) else 0,last_message=msg(i,last))
        w.order.append(i)
    w.choose(1);w.render_rows()
    for i,s in enumerate(['Привет! Ты сегодня свободен?','Да, после шести. А что?','Я нашла классное место для съёмки у реки. Там вечером очень красивый свет.','Давай! Захвачу камеру. Во сколько встречаемся?','В 18:30 у выхода из метро?','Отлично, буду там.','Увидимся на набережной!'],1):
        w.messages[i]=msg(i,s,i%2==0)
    w.draw(True);snap('dark');w.toggle();snap('light')
    w.resize(850,560);w.search.setText('алиса');assert w.list.count()==1
    w.messages[8]=msg(8,'Очень длинное сообщение '*18);w.draw(True);snap('small')
    send('close')
    for _ in range(60):
        b=tdjson.td_receive(.1)
        if b and b'authorizationStateClosed' in b:break
    Path('smoke.ok').write_text('OK')
    sys.exit(0)
send('getOption',name='version')
every(50,w.pump);every(700,lambda:w.render_rows() if w.dirty else None);every(20000,w.load)
sys.exit(app.exec())
