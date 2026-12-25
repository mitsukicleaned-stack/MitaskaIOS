import os,sys,json,time,platform,tkinter as tk
from tkinter import ttk,messagebox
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
if '--test' in sys.argv:
    assert len(parse(seed))>=400
    test=tk.Tk()
    test.withdraw()
    send('getOption',name='version')
    for _ in range(100):
        x=tdjson.td_receive(.1)
        if x and json.loads(x).get('@type')=='optionValueString':
            Path('smoke.ok').write_text(json.loads(x)['value'])
            break
    send('close')
    for _ in range(50):
        raw=tdjson.td_receive(.1)
        if raw and b'authorizationStateClosed' in raw:break
    test.destroy()
    sys.exit(0 if Path('smoke.ok').exists() else 1)

w=tk.Tk()
w.title('Mitaska  •  Windows Preview')
w.geometry('1000x690')
w.minsize(760,510)
w.configure(bg='#eef3f8')
w.option_add('*Font','{Segoe UI} 11')
home=Path(os.environ['LOCALAPPDATA'])/'Mitaska'/'Preview'
home.mkdir(parents=True,exist_ok=True)
try:
    config=json.loads((root/'client.json').read_text())
    assert len(config['hash'])==32 and int(config['id'])>0
except Exception:
    messagebox.showerror('Mitaska','Отсутствует конфигурация. Распакуйте архив целиком.')
    sys.exit(1)
net=Network(send,seed,home)
style=ttk.Style()
style.theme_use('clam')
style.configure('TButton',padding=8,background='#147bbd',foreground='white',borderwidth=0)
style.map('TButton',background=[('active','#14679b'),('disabled','#9eafbe')])
bar=tk.Frame(w,bg='#102338',padx=18,pady=12)
bar.pack(fill='x')
tk.Label(bar,text='Mitaska',font=('Segoe UI',18,'bold'),fg='white',bg='#102338').pack(side='left')
stat=tk.StringVar(value='Подключение…')
hint=tk.StringVar()
stage=tk.Frame(w,bg='white')
stage.pack(fill='both',expand=True,padx=12,pady=10)
tk.Label(w,textvariable=hint,bg='#eef3f8',fg='#884431',wraplength=730).pack(pady=(0,8))
auth=''
selected=0
titles={}
ids=[]
messages={}
closing=False
initialized=False
def settings():
    win=tk.Toplevel(w)
    win.title('Mitaska Connect')
    win.geometry('510x430')
    tk.Label(win,textvariable=stat,pady=16).pack()
    info=tk.StringVar()
    tk.Label(win,textvariable=info).pack()
    box=tk.Listbox(win,exportselection=False)
    box.pack(fill='both',expand=True,padx=18,pady=14)
    hosts=[]
    def refresh():
        if not win.winfo_exists():return
        info.set(f'В базе {len(net.rows)}  ·  Ответили {len(net.fast)}  ·  Источники {len(net.sources)}/6')
        current=hosts[box.curselection()[0]] if box.curselection() else ''
        hosts[:]=sorted(net.fast,key=net.fast.get)
        box.delete(0,'end')
        for h in hosts:box.insert('end',f"  {h}:{net.rows[h]['port']}      {net.fast[h][0]} мс")
        if current in hosts:box.selection_set(hosts.index(current))
        win.after(1000,refresh)
    def change(mode):
        if net.switching:return
        if mode=='Вручную':
            if not box.curselection():return
            net.apply(hosts[box.curselection()[0]])
        elif mode=='Прямое':net.apply('')
        net.mode=mode
        win.destroy()
    for mode in ['Авто','Вручную','Прямое']:
        ttk.Button(win,text=mode,command=lambda m=mode:change(m)).pack(side='left',padx=10,pady=12)
    refresh()
ttk.Button(bar,text='Mitaska Connect',command=settings).pack(side='right')
tk.Label(bar,textvariable=stat,bg='#102338',fg='#9ce3d4',font=('Segoe UI',10)).pack(side='right',padx=12)
def clear():
    for c in stage.winfo_children():c.destroy()
    hint.set('')
def error(r):
    if r.get('@type')=='error':hint.set(r.get('message','Ошибка')[:130])
def login(state):
    global auth,initialized
    s=state['@type']
    if s==auth:return
    auth=s
    clear()
    if s=='authorizationStateClosed':
        w.destroy()
        return
    if s=='authorizationStateWaitTdlibParameters':
        send('setTdlibParameters',error,database_directory=str(home/'db'),files_directory=str(home/'files'),use_file_database=True,use_message_database=True,use_chat_info_database=True,api_id=int(config['id']),api_hash=config['hash'],system_language_code='ru',device_model='PC',system_version=platform.release(),application_version='0.1')
        return
    if s=='authorizationStateReady':
        initialized=True
        chats()
        return
    fields={'PhoneNumber':('Номер телефона с кодом страны','setAuthenticationPhoneNumber','phone_number'),'Code':('Код подтверждения Telegram','checkAuthenticationCode','code'),'Password':('Облачный пароль Telegram','checkAuthenticationPassword','password'),'EmailAddress':('Электронная почта','setAuthenticationEmailAddress','email_address'),'EmailCode':('Код из письма','checkAuthenticationEmailCode','code')}
    kind=s.removeprefix('authorizationStateWait')
    initialized=kind in fields
    frame=tk.Frame(stage,bg='white')
    frame.place(relx=.5,rely=.47,anchor='center')
    tk.Label(frame,text='Вход в Mitaska',font=('Segoe UI',22,'bold'),bg='white',fg='#112942').pack(pady=14)
    if not initialized:
        tk.Label(frame,text=s,bg='white').pack()
        return
    prompt,method,key=fields[kind]
    tk.Label(frame,text=prompt,bg='white').pack(pady=8)
    entry=ttk.Entry(frame,width=34,show='•' if kind in ('Password','Code','EmailCode') else '')
    entry.pack(ipady=6)
    entry.focus_set()
    def submit(*_):
        value=entry.get()
        if not value:return
        if kind=='EmailCode':value={'@type':'emailAddressAuthenticationCode','code':value}
        hint.set('Ожидание ответа…')
        send(method,error,**{key:value})
    entry.bind('<Return>',submit)
    ttk.Button(frame,text='Продолжить',command=submit).pack(fill='x',pady=16)
    tk.Label(frame,text='Неофициальный клиент Telegram на TDLib. Публичные прокси видят ваш IP.\nДля прямого соединения откройте Mitaska Connect.',bg='white',fg='#56687c',font=('Segoe UI',9)).pack()
def chats():
    global listing,history,title,compose
    side=tk.Frame(stage,bg='#edf3fa',width=275)
    side.pack(side='left',fill='y')
    side.pack_propagate(False)
    def logout():
        if messagebox.askyesno('Mitaska','Выйти из аккаунта на этом устройстве?'):send('logOut',error)
    ttk.Button(side,text='Выйти из аккаунта',command=logout).pack(side='bottom',fill='x')
    ttk.Button(side,text='Обновить чаты',command=load).pack(fill='x')
    listing=tk.Listbox(side,exportselection=False,bd=0,highlightthickness=0,bg='#edf3fa',selectbackground='#227fbd',activestyle='none')
    listing.pack(fill='both',expand=True,padx=8,pady=8)
    listing.bind('<<ListboxSelect>>',choose)
    title=tk.Label(stage,text='Выберите чат',bg='white',fg='#142e46',font=('Segoe UI',14,'bold'))
    title.pack(pady=10)
    footer=tk.Frame(stage,bg='white')
    footer.pack(side='bottom',fill='x',padx=12,pady=12)
    compose=ttk.Entry(footer)
    compose.pack(side='left',fill='x',expand=True,ipady=6)
    compose.bind('<Return>',post)
    ttk.Button(footer,text='Отправить',command=post).pack(side='right')
    history=tk.Text(stage,wrap='word',bg='#f6f9fc',bd=0,state='disabled',padx=16,pady=12)
    history.tag_configure('out',foreground='#0666a5',justify='right',spacing3=9)
    history.tag_configure('in',foreground='#182f42',spacing3=9)
    history.pack(fill='both',expand=True,padx=12)
    load()
def load():
    if auth!='authorizationStateReady':return
    def got(r):
        if auth!='authorizationStateReady':return
        if 'chat_ids' not in r:return error(r)
        ids[:]=r['chat_ids']
        listing.delete(0,'end')
        for i in ids:listing.insert('end','  '+titles.get(i,str(i)))
        if selected in ids:listing.selection_set(ids.index(selected))
    send('getChats',got,chat_list={'@type':'chatListMain'},limit=100)
def choose(*_):
    global selected
    if not listing.curselection():return
    if selected:send('closeChat',chat_id=selected)
    selected=ids[listing.curselection()[0]]
    compose.delete(0,'end')
    messages.clear()
    draw()
    title.config(text=titles.get(selected,'Чат'))
    send('openChat',chat_id=selected)
    fetch(selected)
def fetch(chat):
    def got(r):
        if chat!=selected or auth!='authorizationStateReady':return
        if 'messages' not in r:return error(r)
        for m in r['messages']:messages[m['id']]=m
        draw()
    send('getChatHistory',got,chat_id=chat,from_message_id=0,offset=0,limit=50,only_local=False)
def draw():
    history.config(state='normal')
    history.delete('1.0','end')
    for i in sorted(messages)[-100:]:
        m=messages[i]
        c=m['content']
        body=c.get('text',c.get('caption',{})).get('text','') or '['+c['@type']+']'
        prefix=time.strftime('%H:%M',time.localtime(m['date']))
        history.insert('end',prefix+'   '+body+'\n','out' if m['is_outgoing'] else 'in')
    history.config(state='disabled')
    history.see('end')
def post(*_):
    body=compose.get().strip()
    if not selected or not body:return
    chat=selected
    def sent(r):
        if r['@type']=='error':return error(r)
        if selected==chat and auth=='authorizationStateReady':
            if compose.get().strip()==body:compose.delete(0,'end')
            fetch(chat)
    send('sendMessage',sent,chat_id=chat,input_message_content={'@type':'inputMessageText','text':{'@type':'formattedText','text':body,'entities':[]}})
def event(r):
    typ=r['@type']
    cb=callbacks.pop(r.get('@extra'),None)
    if cb:cb[0](r)
    if typ=='updateAuthorizationState':login(r['authorization_state'])
    elif typ=='updateConnectionState':
        if net.ready:net.changed=time.monotonic()
        net.ready=r['state']['@type']=='connectionStateReady'
    elif typ=='updateNewChat':titles[r['chat']['id']]=r['chat']['title']
    elif typ=='updateChatTitle':titles[r['chat_id']]=r['title']
    elif auth=='authorizationStateReady':
        if typ in ('updateNewMessage','updateMessageSendSucceeded','updateMessageSendFailed') and selected==r['message']['chat_id']:
            messages.pop(r.get('old_message_id'),None)
            messages[r['message']['id']]=r['message']
            if typ=='updateMessageSendFailed':hint.set('Не удалось отправить сообщение')
            draw()
        elif typ=='updateDeleteMessages' and r['chat_id']==selected:
            for i in r['message_ids']:messages.pop(i,None)
            draw()
def pump():
    for _ in range(100):
        r=receive()
        if not r:break
        event(r)
        if auth=='authorizationStateClosed':return
    for key,(cb,deadline) in list(callbacks.items()):
        if time.monotonic()>deadline:
            callbacks.pop(key,None)
            cb({'@type':'error','message':'Нет ответа. Проверьте соединение.'})
    if initialized and not closing:net.tick()
    stat.set(('Подключено' if net.ready else 'Соединение…')+'  ·  '+net.mode+'  '+net.active)
    w.after(50,pump)
def close():
    global closing
    closing=True
    send('close')
    w.after(4000,w.destroy)
w.protocol('WM_DELETE_WINDOW',close)
send('getOption',name='version')
w.after(10,pump)
w.mainloop()
