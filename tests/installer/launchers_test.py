# Tests for release/install.bat and update.bat with the launchers added in 0.15.0: Coroq, DarlingLucia, Nerr 7, VIctory
# Bogdy, Vodka's forks, darner's folders and bandaid's own zip.
# Fake launcher folders under %TEMP%, with LOCALAPPDATA, APPDATA and the user folder pointed there: nothing real is touched.
#   python tests/installer/launchers_test.py [part of a test's name]
# run-tests.cmd has the tests for every other launcher and for update.bat.
import os,sys,json,re as _re,shutil,subprocess,tempfile,concurrent.futures as cf
K=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); B=os.path.join(os.path.realpath(tempfile.gettempdir()),'kerosene-launchers-test-%d'%os.getpid()); os.makedirs(B)
def w(p,b=b'x'): os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'wb').write(b if isinstance(b,bytes) else b.encode())
def zipd(d,larp):
    for f in ('install.bat','update.bat'): os.makedirs(d,exist_ok=True); shutil.copy(K+'\\release\\'+f,d)
    w(d+r'\mods\Kerosene.asi',b'NEW KEROSENE-VERSION:0.15.0-alpha: [Kerosene] Despawn Previous'); w(d+r'\mods\ViceHook.dll',b'NEWVH'); w(d+r'\mods\Kerosene\banner.png')
    if larp: w(d+r'\bin\xinput1_4.dll',b'LOADER')
def env(r,**k):
    e={k_:v for k_,v in os.environ.items() if not k_.upper().startswith(('DARNER','COROQ','SUSPECT','VICTORY'))}
    for n in ('la','ra','home','tmp'): os.makedirs(r+'\\'+n,exist_ok=True)
    e.update(LOCALAPPDATA=r+r'\la',APPDATA=r+r'\ra',USERPROFILE=r+r'\home',TEMP=r+r'\tmp',TMP=r+r'\tmp',ONEDRIVE='',KEROSENE_LARP_SEARCH=r+r'\home',KEROSENE_TEST_CLOSED='1',KEROSENE_TEST_OTHER_PADS='0',PATH=r'C:\Windows\System32;C:\Windows;C:\Windows\System32\WindowsPowerShell\v1.0'); e.pop('NoDefaultCurrentDirectoryInExePath',None); e.update(k); return e
# Each run has a console of its own: the one this was started from may be on another code page (the release script's is on
# UTF-8), which changes what install.bat can pass on. cp: the code page to run it with.
def run(r,z,*a,inp=None,cp=None,**k):
    c='"'+('chcp %d >nul & '%cp if cp else '')+'"'+z+'\\install.bat" '+' '.join('"%s"'%x if ' ' in x or '\\' in x else x for x in a)+' /nopause"'
    p=subprocess.run('cmd /d /c '+c,env=env(r,**k),input=(inp or '').encode(),capture_output=True,timeout=110,creationflags=subprocess.CREATE_NO_WINDOW); return p.returncode,p.stdout.decode('mbcs')
COROQ={'schema_version':2,'data':'C:\\Users\\ZoÃ« & <co>\\x','added':1,'library':[{'path':'C:\\g\\game.exe','added':639337702944930666,'ownMods':False,'scale':0.1,'mods':None,'scriptHooks':None,'scriptHooksOff':None}],'mods':[],'scriptHooks':[],'scriptHooksOff':[],'saveCopy':None}
def cset(r,j): w(r+r'\ra\Coroq\settings',j if isinstance(j,(str,bytes)) else json.dumps(j,ensure_ascii=False,separators=(',',':')))
def cget(r): return json.loads(open(r+r'\ra\Coroq\settings','rb').read().decode('utf-8'))
LU={'allowNativeMods':False,'appearance':{'blurPx':14},'cacheDir':'','dataDir':'','revision':639337702944930666,'zz':'Ã©'}
def lucia(d,portable=True,**k):
    w(d+r'\DarlingLucia Launcher.exe'); w(d+r'\bin\DarlingLucia.exe'); w(d+r'\bin\victory.exe')
    if portable: w(d+r'\portable.txt'); w(d+r'\Data\launcher-settings.json',json.dumps(dict(LU,**k),ensure_ascii=False,indent=2))
T=[]
def test(f): T.append(f); return f
def base(n,larp): r=os.path.join(B,n); z=r+r'\zip'; zipd(z,larp); return r,z
def has(p): return os.path.exists(p)
@test
def coroq_basic():
    out=[]
    for larp in (0,1):
        r,z=base('cb%d'%larp,larp); cset(r,COROQ); rc,o=run(r,z,'coroq','/y'); H=r+r'\la\Coroq\kerosene'; j=cget(r); hook=H+r'\ViceHook.dll'
        out+=[('rc0',rc==0),('files',all(os.path.exists(H+'\\'+f) for f in ('Kerosene.asi','ViceHook.dll',r'Kerosene\banner.png',r'Kerosene\version.txt'))),('hook on',j['scriptHooks']==[hook]),('rest same',{**j,'scriptHooks':[]}==COROQ),('bignum',b'639337702944930666' in open(r+r'\ra\Coroq\settings','rb').read()),('noBOM',open(r+r'\ra\Coroq\settings','rb').read()[:1]==b'{'),('backup',any('coroq-settings.json' in f for _,_,f in os.walk(r+r'\la\Coroq\Kerosene-backup'))),('F7 said','menu with F7' in o)]
        rc,o=run(r,z,'coroq','/y'); out+=[('2nd run on already',rc==0 and 'Kerosene is on in Coroq' in o and cget(r)==j)]
        rc,o=run(r,z,'/list'); out+=[('listed','KEROSENE-INSTALL|Coroq|any|coroq|'+H+'|' in o)]
    return out
@test
def coroq_own():
    r,z=base('co',1); j=json.loads(json.dumps(COROQ)); j['scriptHooks']=['D:\\other.dll','C:\\old\\kerosene\\ViceHookCoroq.dll']; j['scriptHooksOff']=['C:\\old\\kerosene\\vicehookcoroq.dll']; j['library'][0].update(ownMods=True,scriptHooks=['E:\\x.dll'],scriptHooksOff=[]); j['library'].append({'path':'q','ownMods':False}); cset(r,j); rc,o=run(r,z,'coroq','/y'); g=cget(r); hook=r+r'\la\Coroq\kerosene\ViceHook.dll'
    return [('rc',rc==0),('old replaced',g['scriptHooks']==['D:\\other.dll',hook]),('off cleared',g['scriptHooksOff']==[]),('ownMods too',g['library'][0]['scriptHooks']==['E:\\x.dll',hook]),('other game untouched',g['library'][1]=={'path':'q','ownMods':False})]
@test
def coroq_bad():
    out=[]
    r,z=base('cm',0); rc,o=run(r,z,'coroq','/y'); out+=[('no settings: one more step',rc==0 and 'ONE MORE STEP: start Coroq once' in o and not os.path.exists(r+r'\ra\Coroq\settings'))]
    for n,b in (('ce',''),('cx','{"schema_version":2,'),('cv','{"scriptHooks":[]}')):
        r,z=base(n,0); cset(r,b); rc,o=run(r,z,'coroq','/y'); out+=[(n+' left alone',open(r+r'\ra\Coroq\settings','rb').read()==b.encode() and "wasn't changed" in o and 'ONE MORE STEP' in o)]
    r,z=base('cf',0); j=dict(COROQ,scriptHooks=['C:\\%d.dll'%i for i in range(16)]); cset(r,j); rc,o=run(r,z,'coroq','/y'); out+=[('16 full',cget(r)==j and 'all 16 are used' in o)]
    return out
@test
def coroq_hook():
    out=[]
    # the starter of an earlier try beside it: put aside, and out of the list
    r,z=base('ch1',1); H=r+r'\la\Coroq\kerosene'; w(H+r'\ViceHookCoroq.dll'); cset(r,dict(COROQ,scriptHooks=[H+r'\ViceHookCoroq.dll'])); rc,o=run(r,z,'coroq','/y'); out+=[('older starter gone',rc==0 and cget(r)['scriptHooks']==[H+r'\ViceHook.dll'] and not has(H+r'\ViceHookCoroq.dll') or print(o))]
    # a ViceHook.dll of the player's own in the list: Kerosene goes beside it, and the list stays as it is
    for n in ('ch2','ch2 ^&(x)!'):
        r,z=base(n,0); d=r+r'\home\my mods'; w(d+r'\ViceHook.dll',b'x'); w(d+r'\other.asi'); q=dict(COROQ,scriptHooks=['E:\\a.dll',d+r'\ViceHook.dll']); cset(r,q); rc,o=run(r,z,'coroq','/y'); out+=[(n+' beside their ViceHook',rc==0 and has(d+r'\Kerosene.asi') and has(d+r'\other.asi') and not has(r+r'\la\Coroq\kerosene') and cget(r)==q or print(o))]
        rc,o=run(r,z,'/list'); out+=[(n+' listed there','KEROSENE-INSTALL|Coroq|any|coroq|'+d+'|' in o or print(o))]
    # one that isn't there any more doesn't count
    r,z=base('ch3',0); cset(r,dict(COROQ,scriptHooks=['E:\\gone\\ViceHook.dll'])); rc,o=run(r,z,'coroq','/y'); H=r+r'\la\Coroq\kerosene'; out+=[('a missing one is passed over',rc==0 and cget(r)['scriptHooks']==['E:\\gone\\ViceHook.dll',H+r'\ViceHook.dll'] or print(o))]
    # a game's own list that starts another ViceHook: said, and nothing written
    r,z=base('ch4',0); d=r+r'\home\own'; w(d+r'\ViceHook.dll'); q=json.loads(json.dumps(COROQ)); q['library'][0].update(ownMods=True,scriptHooks=[d+r'\ViceHook.dll']); cset(r,q); rc,o=run(r,z,'coroq','/y'); out+=[('own list with another ViceHook',cget(r)==q and 'only one can run' in o and 'ONE MORE STEP' in o or print(o))]
    # switched off by the player before: on again, once
    r,z=base('ch5',0); H=r+r'\la\Coroq\kerosene'; cset(r,dict(COROQ,scriptHooksOff=[H+r'\ViceHook.dll'])); rc,o=run(r,z,'coroq','/y'); g=cget(r); out+=[('on again',g['scriptHooks']==[H+r'\ViceHook.dll'] and g['scriptHooksOff']==[])]
    return out
@test
def coroq_profile():
    r,z=base('cp ^&(x)',0); pd=r+r'\prof'; w(pd+r'\Roaming\Coroq\settings',json.dumps(COROQ)); rc,o=run(r,z,'coroq','/y',COROQ_PROFILE_DIR=pd); j=json.load(open(pd+r'\Roaming\Coroq\settings',encoding='utf-8')); return [('profile dir, ^&() in path',rc==0 and j['scriptHooks']==[pd+r'\Local\Coroq\kerosene\ViceHook.dll'])]
@test
def lucia_basic():
    out=[]
    for n,larp,arg in (('lb0',0,''),('lb1',1,''),('lx^&(q)',1,r'\bin\victory.exe'),('lf',0,r'\DarlingLucia Launcher.exe'),('ld',1,r'\Data\Mods')):
        r,z=base(n,larp); d=r+r'\home\Games\DL 2'; lucia(d)
        if arg.endswith('Mods'): os.makedirs(d+arg)
        old=open(d+r'\Data\launcher-settings.json','rb').read(); rc,o=run(r,z,d+arg,'/y'); new=open(d+r'\Data\launcher-settings.json','rb').read()
        out+=[(n+' files',rc==0 and all(os.path.exists(d+'\\Data\\Mods\\'+f) for f in ('Kerosene.asi','ViceHook.dll',r'Kerosene\banner.png'))),(n+' only the switch',new==old.replace(b'"allowNativeMods": false',b'"allowNativeMods": true')),(n+' not VIctory',not os.path.exists(r+r'\la\victory')),(n+' F9','menu with F9' in o)]
        rc,o=run(r,z,'/list'); out+=[(n+' listed','KEROSENE-INSTALL|DarlingLucia|any|'+d+'|'+d+r'\Data\Mods|' in o)]
        rc,o=run(r,z,'/which',d+arg); out+=[(n+' which','DarlingLucia|any|'+d+'|' in o)]
    return out
@test
def lucia_more():
    out=[]
    r,z=base('li',0); d=r+r'\home\prog'; lucia(d,False); L=r+r'\la\DarlingLucia'; w(L+r'\launcher-settings.json',json.dumps(LU)); rc,o=run(r,z,d,'/y'); out+=[('installed copy',rc==0 and os.path.exists(L+r'\Mods\Kerosene.asi') and json.load(open(L+r'\launcher-settings.json'))['allowNativeMods'] is True)]
    r,z=base('la1',0); w(r+r'\la\DarlingLucia\launcher-settings.json',json.dumps(LU)); rc,o=run(r,z,'/y'); out+=[('installed found by itself',rc==0 and os.path.exists(r+r'\la\DarlingLucia\Mods\Kerosene.asi'))]
    r,z=base('lr',1); d=r+r'\home\DL'; lucia(d,dataDir='.\\Elsewhere'); rc,o=run(r,z,d,'/y'); out+=[('relative dataDir',os.path.exists(d+r'\Elsewhere\Mods\Kerosene.asi') and not os.path.exists(d+r'\Data\Mods'))]
    r,z=base('la2',1); d=r+r'\home\DL'; lucia(d,dataDir=r+r'\far'); rc,o=run(r,z,d,'/y'); out+=[('absolute dataDir',os.path.exists(r+r'\far\Mods\Kerosene.asi'))]
    r,z=base('lp',0); d=r+r'\home\DL'; lucia(d); w(d+r'\Data\launcher-settings.pending'); rc,o=run(r,z,d,'/y'); out+=[('pending: left alone',json.load(open(d+r'\Data\launcher-settings.json',encoding='utf-8'))['allowNativeMods'] is False and 'ONE MORE STEP' in o)]
    r,z=base('ln',0); d=r+r'\home\DL'; lucia(d); os.remove(d+r'\Data\launcher-settings.json'); rc,o=run(r,z,d,'/y'); out+=[('no settings yet',rc==0 and 'ONE MORE STEP' in o and os.path.exists(d+r'\Data\Mods\Kerosene.asi'))]
    r,z=base('lo',0); d=r+r'\home\DL'; lucia(d); w(d+r'\Data\Mods\Kerosene.asi.disabled'); rc,o=run(r,z,d,'/y'); out+=[('.disabled moved',not os.path.exists(d+r'\Data\Mods\Kerosene.asi.disabled') and 'switched-off copy' in o)]
    return out
@test
def finds():
    out=[]
    r,z=base('f1',0); d=r+r'\home\Desktop\launchers\DL'; lucia(d); rc,o=run(r,z,inp='1Y'); out+=[('vd: portable found on the desktop',os.path.exists(d+r'\Data\Mods\Kerosene.asi'))]
    r,z=base('f2',0); d=r+r'\home\Desktop\DL'; lucia(d); cset(r,COROQ); os.makedirs(r+r'\la\victory'); os.makedirs(r+r'\la\darner'); rc,o=run(r,z,inp='1A'); out+=[('vd: all four',all(os.path.exists(x) for x in (d+r'\Data\Mods\Kerosene.asi',r+r'\la\Coroq\kerosene\Kerosene.asi',r+r'\la\victory\mods\Kerosene.asi',r+r'\la\darner\mods\Kerosene.asi')) or print(o))]
    r,z=base('f3',0); cset(r,COROQ); os.makedirs(r+r'\la\victory'); rc,o=run(r,z,'/y'); out+=[('vd /y: VIctory as before',os.path.exists(r+r'\la\victory\mods\Kerosene.asi') and not os.path.exists(r+r'\la\Coroq\kerosene'))]
    r,z=base('f4',1); cset(r,COROQ); d=r+r'\home\DL'; lucia(d); rc,o=run(r,z,inp='1A'); out+=[('larp: both',os.path.exists(r+r'\la\Coroq\kerosene\Kerosene.asi') and os.path.exists(d+r'\Data\Mods\Kerosene.asi') or print(o))]
    r,z=base('f5',0); cset(r,COROQ); d=r+r'\home\far\DL'; lucia(d); rc,o=run(r,z,inp='1N'+d+'\r\n'); out+=[('vd: N asks for a folder','File or folder' in o or 'Drag the file' in o)]
    return out
def nerr7(d,played=True,opt='console_model = series-x\r\nrain_fix = on\r\n'):
    w(d+r'\Nerr.exe'); w(d+r'\runtime\bin\hustler_game.dll'); w(d+r'\runtime\bin\hustler.exe')
    if played: w(d+r'\runtime\bin\larp.exe')
    if opt is not None: w(d+r'\runtime\options.ini',opt)
@test
def nerr():
    out=[]
    for n,arg,pl in (('n0','',True),('n1','',False),('n^&2',r'\Nerr.exe',False),('n3',r'\runtime',True),('n4',r'\runtime\bin',False)):
        r,z=base(n,1); d=r+r'\home\Nerr-7.0'; nerr7(d,pl); rc,o=run(r,z,d+arg,'/y'); R=d+r'\runtime'
        out+=[(n+' files',rc==0 and all(os.path.exists(R+'\\kerosene\\'+f) for f in ('Kerosene.asi','ViceHook.dll',r'Kerosene\banner.png'))),(n+' no loader, no mods',not os.path.exists(R+r'\bin\xinput1_4.dll') and not os.path.exists(R+r'\mods')),(n+' trainer',open(R+r'\options.ini','rb').read()==b'console_model = series-x\r\nrain_fix = on\r\ntrainer = kerosene\r\n'),(n+' F11','menu with F11' in o)]
        rc,o=run(r,z,'/list'); out+=[(n+' list','KEROSENE-INSTALL|Nerr 7|larp|'+R+'|'+R+r'\kerosene|' in o)]
        rc,o=run(r,z,'/which',d+(arg if not arg.endswith('exe') else '')); out+=[(n+' which','|Nerr 7|larp|'+R+'|'+R+r'\kerosene|' in o)]
        rc,o=run(r,z,'/which',R+r'\kerosene'); out+=[(n+' which kerosene','|Nerr 7|larp|'+R+'|' in o)]
        rc,o=run(r,z,d,'/y'); out+=[(n+' again',rc==0 and 'Kerosene is on in Nerr' in o)]
    for i,(a,b) in enumerate((('trainer = off\r\nx = 1\r\n','trainer = kerosene\r\nx = 1\r\n'),('x = 1\r\n  trainer=menyoo  \r\n','x = 1\r\n  trainer=kerosene  \r\n'),('x = 1','x = 1\r\ntrainer = kerosene\r\n'),(None,'trainer = kerosene\r\n'),('a = b\nq = c\n','a = b\nq = c\ntrainer = kerosene\n'),('trainer = off\r\ntrainer = menyoo\r\n','trainer = kerosene\r\ntrainer = kerosene\r\n'))):
        r,z=base('no%d'%i,1); d=r+r'\home\N'; nerr7(d,opt=a); rc,o=run(r,z,d,'/y'); g=open(d+r'\runtime\options.ini','rb').read().decode(); out+=[('options %d %r'%(i,g),g==b)]
    r,z=base('nu',1); d=r+r'\home\N'; nerr7(d); R=d+r'\runtime'; w(d+r'\Nerr Launcher.exe'); w(R+r'\mods\Kerosene.asi','old'); w(R+r'\mods\ViceHook.dll','old'); w(R+r'\mods\Kerosene\settings.ini','mine'); w(R+r'\mods\other.asi','o'); w(R+r'\mods\ViceHook.ini','vh'); w(R+r'\bin\xinput1_4.dll','LOADER'); rc,o=run(r,z,d,'/y')
    out+=[('upgraded: old out',rc==0 and not any(os.path.exists(R+x) for x in (r'\mods\Kerosene.asi',r'\mods\ViceHook.dll',r'\bin\xinput1_4.dll'))),('its data folder stays',has(R+r'\mods\Kerosene\settings.ini')),('settings carried',open(R+r'\kerosene\Kerosene\settings.ini').read()=='mine'),('other mod left',os.path.exists(R+r'\mods\other.asi') and 'other mods are still' in o),('said',"Your settings from" in o),('ViceHook.ini carried',open(R+r'\kerosene\ViceHook.ini').read()=='vh')]
    r,z=base('nh',1); d=r+r'\home\Hustler'; w(d+r'\bin\hustler_game.dll'); w(d+r'\bin\hustler.exe'); w(r+r'\home\H2\runtime\bin\hustler_game.dll'); a=run(r,z,d,'/y'); b=run(r,z,'/y'); out+=[('another Hustler build is not Nerr 7',a[0]==1 and b[0]==1 and not has(d+r'\kerosene') and not has(r+r'\home\H2\runtime\kerosene'))]
    r,z=base('nm',1); d=r+r'\home\N'; nerr7(d); w(d+r'\runtime\bin\xinput1_4.dll','VISE'); rc,o=run(r,z,d,'/y'); out+=[('foreign loader kept',open(d+r'\runtime\bin\xinput1_4.dll').read()=='VISE'),('no settings line',"Your settings from" not in o)]
    # an older release's loader that never ran (no log): it goes, or Nerr 7 won't start and larp-more-better loads Kerosene twice
    old=b'MZ\0\0'+'ProductName\0ViceHook\0'.encode('utf-16-le'); other=b'MZ\0\0'+'ProductName\0Some Mod\0'.encode('utf-16-le')
    for i,(b_,gone) in enumerate(((old,True),(other,False))):
        r,z=base('nl^&%d'%i,1); d=r+r'\home\N'; nerr7(d); w(d+r'\runtime\mods\Kerosene.asi','old'); w(d+r'\runtime\mods\ViceHook.dll','old'); w(d+r'\runtime\bin\xinput1_4.dll',b_); rc,o=run(r,z,d,'/y'); out+=[('Nerr 7 loader that never ran %d'%i,rc==0 and has(d+r'\runtime\bin\xinput1_4.dll')!=gone or print(o))]
        r,z=base('ml%d'%i,1); d=r+r'\home\larp'; w(d+r'\bin\larp.exe'); w(d+r'\BUILD.txt','larp-more-better v0.6.3 for Windows x64\r\n'); w(d+r'\bin\xinput1_4.dll',b_); rc,o=run(r,z,d,'/y'); out+=[('larp-more-better loader that never ran %d'%i,rc==0 and has(d+r'\mods\Kerosene.asi') and has(d+r'\bin\xinput1_4.dll')!=gone or print(o))]
    r,z=base('n6',1); d=r+r'\home\N6'; w(d+r'\Nerr.exe'); w(d+r'\runtime\bin\larp.exe'); w(d+r'\runtime\options.ini','a = b\r\n'); rc,o=run(r,z,d,'/y'); out+=[('Nerr 6 old way',rc==0 and os.path.exists(d+r'\runtime\mods\Kerosene.asi') and os.path.exists(d+r'\runtime\bin\xinput1_4.dll') and open(d+r'\runtime\options.ini').read()=='a = b\n')]
    r,z=base('nf',1); d=r+r'\home\Desktop\Nerr-7.0'; nerr7(d,False); rc,o=run(r,z,'/y'); out+=[('fresh Nerr 7 found by itself',rc==0 and os.path.exists(d+r'\runtime\kerosene\Kerosene.asi'))]
    return out
# larp-more-better 0.9 (0.15.5, #570, #594): larp.exe beside larp-launcher.exe, made by Native Setup; no BUILD.txt.
def lmb9(d,setup=True):
    for f in ('larp-launcher.exe','larp_runtime.dll','larp_hal.dll','release-manifest.json',r'bin\fsr\a.dll',r'bin\xess\b.dll'): w(d+'\\'+f)
    w(d+r'\README.txt','LMB LAUNCHER v0.9.1\r\n')
    if setup:
        for f in ('larp.exe','larp-manifest.json','lmb.toml'): w(d+'\\'+f)
@test
def more_better_9():
    out=[]; NEW=b'NEW KEROSENE-VERSION:0.15.0-alpha:'
    good=lambda d: all(has(d+'\\mods\\'+f) for f in ('Kerosene.asi','ViceHook.dll',r'Kerosene\banner.png')) and open(d+r'\mods\Kerosene.asi','rb').read().startswith(NEW) and not has(d+r'\xinput1_4.dll') and not has(d+r'\bin\xinput1_4.dll')
    for n,arg,setup in (('m0','',True),('m1','',False),('m^&(2',r'\larp-launcher.exe',True),('m3',r'\larp.exe',True),('m4',r'\larp-launcher.exe',False)):
        r,z=base(n,1); d=r+r'\home\GTA [6]\LarpMoreBetter-0.9.1'; lmb9(d,setup); rc,o=run(r,z,d+arg,'/y')
        out+=[(n+' files, no loader',rc==0 and good(d) or print(o)),(n+' F4','menu with F4 (larp-more-better' in o)]
        rc,o=run(r,z,'/list'); out+=[(n+' listed','KEROSENE-INSTALL|larp-more-better|larp|'+d+'|'+d+r'\mods|0.15.0-alpha' in o or print(o))]
        for a in ('',r'\mods'): rc,o=run(r,z,'/which',d+a); out+=[(n+' which '+a,'|larp-more-better|larp|'+d+'|'+d+r'\mods|' in o or print(o))]
    # found by itself, before and after Native Setup, and beside an older one
    for n,setup in (('ma',True),('mb',False)):
        r,z=base(n,1); d=r+r'\home\Desktop\launchers\LarpMoreBetter-0.9.1'; lmb9(d,setup); rc,o=run(r,z,'/y'); out+=[(n+' found by itself',rc==0 and good(d) and 'Found larp-more-better' in o or print(o))]
    r,z=base('mc',1); d=r+r'\home\Desktop\LarpMoreBetter-0.9.1'; e=r+r'\home\Desktop\LarpMoreBetter-0.8.1'; lmb9(d); w(e+r'\larp-launcher.exe'); w(e+r'\bin\larp.exe'); w(e+r'\bin\BUILD.txt','LarpMoreBetter 0.8.1 for Windows x64\r\n'); rc,o=run(r,z,inp='1A'); out+=[('0.8 and 0.9 together',good(d) and good(e) or print(o))]
    # an older copy, with loaders beside larp.exe and in bin, and an older ViceHook in bin
    old=b'MZ\0\0'+'ProductName\0ViceHook\0'.encode('utf-16-le')
    for n,b_ in (('md',b'LOADER'),('me',old)):
        r,z=base(n,1); d=r+r'\home\LMB'; lmb9(d); w(d+r'\mods\Kerosene.asi','old'); w(d+r'\mods\ViceHook.dll','old'); w(d+r'\mods\ViceHookLoader.log'); w(d+r'\mods\Kerosene\settings.ini','mine'); w(d+r'\mods\other.asi','o'); w(d+r'\xinput1_4.dll',b_); w(d+r'\bin\xinput1_4.dll',b_); w(d+r'\bin\ViceHook.dll','older'); rc,o=run(r,z,d,'/y')
        out+=[(n+' loaders and stray ViceHook out',rc==0 and good(d) and not has(d+r'\bin\ViceHook.dll') or print(o)),(n+' settings and other mods stay',open(d+r'\mods\Kerosene\settings.ini').read()=='mine' and has(d+r'\mods\other.asi')),(n+' saved',sum('xinput1_4' in f for _,_,fs in os.walk(d+r'\Kerosene-backup') for f in fs)==2)]
    # another mod's file beside larp.exe stays, even with ViceHook's log there
    r,z=base('mf',1); d=r+r'\home\LMB'; lmb9(d); w(d+r'\xinput1_4.dll','VISE'); w(d+r'\mods\ViceHookLoader.log'); w(r+r'\home\mods\ViceHook.dll'); rc,o=run(r,z,d,'/y'); out+=[('another mod stays, and is named',rc==0 and open(d+r'\xinput1_4.dll').read()=='VISE' and "another mod's xinput1_4.dll" in o or print(o)),('a mods folder above is named','one folder up' in o and '"'+r+r'\home\mods"' in o)]
    # larp.exe copied into bin, as people were told to do for 0.15.0
    for n,arg in (('mg',''),('mh',r'\bin')):
        r,z=base(n,1); d=r+r'\home\LMB'; lmb9(d); w(d+r'\bin\larp.exe'); rc,o=run(r,z,d+arg,'/y'); out+=[(n+' larp.exe copied into bin',rc==0 and good(d) and 'larp-more-better' in o or print(o))]
    # not larp-more-better
    r,z=base('mi',1); d=r+r'\home\larp'; w(d+r'\bin\larp.exe'); w(d+r'\larp-launcher.exe'); w(d+r'\release-manifest.json'); rc,o=run(r,z,d,'/y'); out+=[('larp with a launcher stays larp',rc==0 and has(d+r'\bin\xinput1_4.dll') and 'larp|larp|' in open(r+r'\la\Kerosene\installs.txt').read())]
    r,z=base('mj',1); d=r+r'\home\x'; w(d+r'\larp-launcher.exe'); rc,o=run(r,z,d,'/y'); out+=[('a launcher alone is refused',rc==1 and not has(d+r'\mods') and 'larp-launcher.exe' in o)]
    r,z=base('mk',0); d=r+r'\home\LMB'; lmb9(d); rc,o=run(r,z,d,'/y'); out+=[('the other zip says so',rc==1 and '-larp.zip' in o and not has(d+r'\mods') or print(o))]
    return out
@test
def bandaid():
    r,z=base('bz',1); d=r+r'\home\B'; w(d+r'\Bandaid.exe'); w(d+r'\bin\larp.exe'); rc,o=run(r,z,d,'/y'); r2,z2=base('bz2',1); d2=r2+r'\home\B'; w(d2+r'\Bandaid.exe'); w(d2+r'\bin\larp.exe'); rc2,o2=run(r2,z2,d2+r'\Bandaid.exe','/y'); a=run(r,z,'/list')[1]
    return [('zip layout',rc==0 and os.path.exists(d+r'\mods\Kerosene.asi') and os.path.exists(d+r'\bin\xinput1_4.dll') and not os.path.exists(d+r'\xinput1_4.dll')),('exe dragged',rc2==0 and os.path.exists(d2+r'\bin\xinput1_4.dll')),('list','|bandaid|larp|'+d+'|' in a or print(a)),('no cargo text','cargo' not in o)]
@test
def coroq_reviewed():
    r,z=base('cr',0); pd=r+r'\prof'; w(pd+r'\Roaming\Coroq\settings',json.dumps(COROQ)); run(r,z,'coroq','/y',COROQ_PROFILE_DIR=pd.replace('\\','/')+'/'); j=json.load(open(pd+r'\Roaming\Coroq\settings',encoding='utf-8')); out=[('slashes in COROQ_PROFILE_DIR',j['scriptHooks']==[pd+r'\Local\Coroq\kerosene\ViceHook.dll'] or print(j['scriptHooks']))]
    r,z=base('cq',0); q=json.loads(json.dumps(COROQ)); q['library'][0]['scriptHooks']=['E:\\x.dll']; cset(r,q); run(r,z,'coroq','/y'); out+=[('resting own list too',len(cget(r)['library'][0]['scriptHooks'])==2)]; return out
@test
def darner_copies():
    out=[]
    new=lambda m: has(m+r'\Kerosene.asi') and open(m+r'\Kerosene.asi','rb').read().startswith(b'NEW')
    r,z=base('d1',0); d=r+r'\home\GTA6'; w(d+r'\darner.exe'); w(d+r'\mods\Kerosene.asi','old'); w(d+r'\mods\ViceHook.dll','old'); w(d+r'\mods\Kerosene\settings.ini','mine'); w(d+r'\mods\addon.asi','o'); D=r+r'\la\darner\mods'
    rc,o=run(r,z,d,'/y'); out+=[('copy beside darner.exe updated in place',rc==0 and new(d+r'\mods') and open(d+r'\mods\ViceHook.dll').read()=='NEWVH'),('its settings and addon stay',open(d+r'\mods\Kerosene\settings.ini').read()=='mine' and has(d+r'\mods\addon.asi')),('new in darner',new(D)),('said',"darner loads this one first" in o)]
    a=run(r,z,'/list')[1]; out+=[('both listed',a.count('INSTALL|darner|')==2 or print(a))]
    r,z=base('d2',0); w(r+r'\home\G\Sub\darner.exe'); w(r+r'\home\G\mods\Kerosene.asi','old'); D=r+r'\la\darner\mods'; w(D+r'\Kerosene\settings.ini','newer'); w(r+r'\home\G\mods\Kerosene\settings.ini','older'); rc,o=run(r,z,r+r'\home\G\Sub\darner.exe','/y'); out+=[('folder above',rc==0 and new(r+r'\home\G\mods') and new(D)),('both keep their settings',open(D+r'\Kerosene\settings.ini').read()=='newer' and open(r+r'\home\G\mods\Kerosene\settings.ini').read()=='older')]
    r,z=base('d5',1); d=r+r'\home\Two'; w(d+r'\vodka.exe'); run(r,z,d,'/y'); w(d+r'\darner.exe'); z0=r+r'\zip0'; zipd(z0,0); rc,o=run(r,z0,d+r'\darner.exe','/y'); out+=[("Vodka's copy in the same folder stays",rc==0 and new(d+r'\mods') and '|Vodka|larp|'+d+'|' in run(r,z,'/list')[1])]
    r,z=base('d3',0); h=r+r'\home\Picked'; w(r+r'\la\darner\folders.txt','DARNER_HOME='+h+'\n'); w(h+r'\darner-settings.txt','A=1\n'); w(h+r'\mods\Kerosene.asi','old'); w(h+r'\mods\Kerosene\settings.ini','mine'); rc,o=run(r,z,'darner','/y'); D=r+r'\la\darner\mods'; out+=[('picked home: settings copied',rc==0 and new(D) and new(h+r'\mods') and open(D+r'\Kerosene\settings.ini').read()=='mine'),('line in its settings','DARNER_MODS=1' in open(h+r'\darner-settings.txt').read())]
    a=run(r,z,'/list')[1]; out+=[('listed', '|darner|vd|darner|'+D+'|' in a or print(a)),('home pasted','|darner|vd|darner|'+D+'|' in run(r,z,'/which',h)[1])]
    r,z=base('d4',0); shutil.copytree(z,r+r'\home\GTA6'); d=r+r'\home\GTA6'; w(d+r'\darner.exe'); rc,o=run(r,d,d,'/y'); out+=[('zip extracted beside darner.exe: kept',rc==0 and has(d+r'\mods\Kerosene.asi') and has(r+r'\la\darner\mods\Kerosene.asi'))]
    return out
@test
def bogdy():
    out=[]
    for i,(l,a) in enumerate(((0,''),(1,''),(0,r'\victory-amd.exe'),(1,r'\victory-amd.exe'),(0,r'\mods'))):
        r,z=base('b%d'%i,l); d=r+r'\home\Bog & dy'; w(d+r'\victory-amd.exe'); w(d+r'\mods\BogdyMenu.asi','bm'); rc,o=run(r,z,d+a,'/y')
        out+=[('b%d in'%i,rc==0 and has(d+r'\mods\Kerosene.asi') and not has(r+r'\la\victory\mods') and not has(d+r'\xinput1_4.dll')),('b%d its menu left, said'%i,has(d+r'\mods\BogdyMenu.asi') and 'set its menu to Off' in o),('b%d list'%i,'|VIctory Bogdy|any|'+d+'|'+d+r'\mods|' in run(r,z,'/list')[1]),('b%d which'%i,'|VIctory Bogdy|any|'+d+'|' in run(r,z,'/which',d+r'\mods')[1])]
    return out
@test
def vodka_forks():
    out=[]
    for n,x in (('Vodka Continued','vodka-continued.exe'),('Tequila','tequila.exe'),('Vodka','vodka.exe')):
        r,z=base('v'+x[:9],1); d=r+r'\home\V'; w(d+'\\'+x); rc,o=run(r,z,d+'\\'+x,'/y'); out+=[(n+' launcher','|'+n+'|larp|'+d+'|' in run(r,z,'/which',d+'\\'+x[:-4]+'-launcher.exe')[1] or not w(d+'\\'+x[:-4]+'-launcher.exe') and '|'+n+'|larp|'+d+'|' in run(r,z,'/which',d+'\\'+x[:-4]+'-launcher.exe')[1]),(n+' in',rc==0 and has(d+r'\mods\Kerosene.asi') and has(d+r'\xinput1_4.dll')),(n+' list','|'+n+'|larp|'+d+'|' in run(r,z,'/list')[1])]
    r,z=base('vA',1); d=r+r'\la\vodka-continued'; w(d+r'\vodka-continued.exe'); rc,o=run(r,z,'/y'); out+=[('Americas Launcher folder found',rc==0 and has(d+r'\mods\Kerosene.asi'))]
    r,z=base('vD',1); d=r+r'\la\AmericasLauncher\sources\vodka\target\release'; w(d+r'\vodka.exe'); w(d+r'\deps\vodka.exe'); rc,o=run(r,z,d+r'\deps','/y'); out+=[('deps: the folder above',rc==0 and has(d+r'\mods\Kerosene.asi') and not has(d+r'\deps\mods'))]
    return out
@test
def tequila_native():
    # Its native version runs from native\tequila.exe; both versions load the mods beside the tequila.exe above it (0.15.5).
    def teq(d):
        for f in ('tequila.exe','tequila-launcher.exe',r'native\tequila.exe',r'native\tequila-native.exe'): w(d+'\\'+f)
    out=[]
    for i,a in enumerate((r'\native\tequila.exe',r'\native','\\native\\',r'\tequila.exe',r'\tequila-launcher.exe','',None)):
        r,z=base('tn%d'%i,1); d=r+r'\home\Desktop\Te & q'; teq(d); rc,o=run(r,z,*([d+a] if a is not None else []),'/y'); l=run(r,z,'/list')[1]
        out+=[('tequila %s: beside the main program'%a,rc==0 and has(d+r'\mods\Kerosene.asi') and has(d+r'\xinput1_4.dll') and not has(d+r'\native\mods') and not has(d+r'\native\xinput1_4.dll') or print(o)),('tequila %s: listed once'%a,l.count('KEROSENE-INSTALL|')==1 and '|Tequila|larp|'+d+'|'+d+r'\mods|' in l)]
        out+=[('tequila %s: which'%a,a is None or '|Tequila|larp|'+d+'|' in run(r,z,'/which',d+a)[1])]
    for i,mine in enumerate((False,True)):
        r,z=base('to%d'%i,1); d=r+r'\home\T'; teq(d); n=d+r'\native'
        w(n+r'\mods\Kerosene.asi','old'); w(n+r'\mods\ViceHook.dll','old'); w(n+r'\mods\ViceHookLoader.log'); w(n+r'\mods\Kerosene\settings.ini','native'); w(n+r'\mods\other.asi','other'); w(n+r'\xinput1_4.dll','old loader')
        if mine: w(d+r'\mods\Kerosene\settings.ini','mine')
        w(r+r'\la\Kerosene\installs.txt','Tequila|larp|'+n+'|'+n+'\\mods\r\n'); rc,o=run(r,z,n,'/y'); s=open(d+r'\mods\Kerosene\settings.ini').read() if has(d+r'\mods\Kerosene\settings.ini') else ''
        out+=[('tequila: 0.15.0 in native comes along'+' (settings there already)'*mine,rc==0 and s==('mine' if mine else 'native') and has(d+r'\mods\Kerosene.asi') and not has(n+r'\mods\Kerosene.asi') and not has(n+r'\mods\ViceHook.dll') and not has(n+r'\xinput1_4.dll') and has(n+r'\mods\other.asi') or print(rc,o)),('tequila: then listed once',run(r,z,'/list')[1].count('KEROSENE-INSTALL|')==1)]
    r,z=base('tv',1); d=r+r'\home\native'; w(d+r'\vodka.exe'); rc,o=run(r,z,d,'/y'); out+=[('a Vodka in a folder called native stays where it is',rc==0 and has(d+r'\mods\Kerosene.asi'))]
    return out
@test
def lucia_review():
    out=[]
    r,z=base('r1',0); p=r+r'\home\Launchers'; lucia(p); D=r+r'\la\darner\mods'
    for n in ('darner','foxhound'): w(p+'\\'+n+'\\'+n+'.exe'); run(r,z,p+'\\'+n,'/y'); out+=[(n+' beside the launcher is not DarlingLucia',not has(p+r'\Data\Mods'))]
    out+=[('they got theirs',has(D+r'\Kerosene.asi') and has(r+r'\la\victory\mods\Kerosene.asi'))]
    r,z=base('r2',0); lucia(z); w(z+r'\victory-amd.exe'); w(z+r'\darner'); w(z+r'\victory'); rc,o=run(r,z,'darner','/y'); out+=[('names stay names',has(D.replace('\\r1\\','\\r2\\')+r'\Kerosene.asi') and not has(z+r'\Data\Mods'))]
    r,z=base('r3',0); d=r+r'\home\All'; lucia(d); w(d+r'\darner.exe'); w(d+r'\victory-amd.exe'); rc,o=run(r,z,d+r'\darner.exe','/y'); out+=[('a dragged darner.exe is darner',has(r+r'\la\darner\mods\Kerosene.asi') and not has(d+r'\Data\Mods') and not has(d+r'\mods') or print(o))]
    r,z=base('r4',0); d=r+r'\home\DL'; far=r+'\\\u4e2d\u6587'; lucia(d,dataDir=far); rc,o=run(r,z,d,'/y',cp=437); out+=[('data folder this window cannot name: stops',rc==1 and "can't pass on" in o and sorted(os.listdir(r))==['home','la','ra','tmp','zip'] or print(rc,o,os.listdir(r)))]
    r,z=base('r4u',0); d=r+r'\home\DL'; far=r+'\\\u4e2d\u6587'; lucia(d,dataDir=far); rc,o=run(r,z,d,'/y',cp=65001); out+=[('data folder a UTF-8 window can name: goes there',rc==0 and has(far+r'\Mods\Kerosene.asi') and sorted(os.listdir(r))==['home','la','ra','tmp','zip','\u4e2d\u6587'] or print(rc,o,os.listdir(r)))]
    r,z=base('r5',0); d=r+r'\home\DL'; lucia(d); os.makedirs(d+r'\Data\Mods'); rc,o=run(r,z,d+'\\Data\\Mods\\','/y'); out+=[('trailing backslash',rc==0 and has(d+r'\Data\Mods\Kerosene.asi'))]
    r,z=base('r6',0); d=r+r'\home\DL'; lucia(d); w(d+r'\Data\launcher-settings.json','{broken'); rc,o=run(r,z,d,'/y'); out+=[('broken settings: its own text',"couldn't be changed" in o and 'Profile switched' not in o)]
    r,z=base('r7',0); od=r+r'\od'; lucia(od+r'\Desktop\DL'); rc,o=run(r,z,inp='1Y',ONEDRIVE=od); out+=[('OneDrive desktop',has(od+r'\Desktop\DL\Data\Mods\Kerosene.asi') or print(o))]
    r,z=base('r8',0); w(r+r'\home\x\victory-amd.exe'); rc,o=run(r,z,r+r'\home\x','/y'); out+=[('Bogdy without its menu: nothing to say','ONE MORE' not in o and 'Until then' not in o and rc==0)]
    return out
@test
def coroq_review():
    out=[]
    r,z=base('q1',0); cset(r,COROQ); os.makedirs(r+r'\la\Coroq\mods'); rc,o=run(r,z,r+r'\la\Coroq\mods','/y'); out+=[('its mods folder means Coroq',rc==0 and has(r+r'\la\Coroq\kerosene\Kerosene.asi') and not has(r+r'\la\Coroq\mods\Kerosene.asi'))]
    r,z=base('q2',0); cset(r,COROQ); rc,o=run(r,z,r+'\\la\\Coroq\\','/y'); out+=[('trailing backslash',rc==0 and has(r+r'\la\Coroq\kerosene\Kerosene.asi') or print(o))]
    r,z=base('q3',0); cset(r,COROQ); rc,o=run(r,z,inp='2coroq\r\n'); out+=[('typed at the prompt',has(r+r'\la\Coroq\kerosene\Kerosene.asi') or print(o))]
    r,z=base('q4 & ^x',0); cset(r,'{}'); rc,o=run(r,z,'coroq','/y'); H=r+r'\la\Coroq\kerosene\ViceHook.dll'; out+=[('path printed whole','"'+H+'"' in o and rc==0 or print(o))]
    r,z=base('q5',0); j=json.loads(json.dumps(COROQ)); j['library'][0]['scriptHooks']=['C:\\%d.dll'%i for i in range(16)]; cset(r,j); rc,o=run(r,z,'coroq','/y'); g=cget(r); out+=[('a full resting list blocks nothing',len(g['scriptHooks'])==1 and g['library']==j['library'])]
    r,z=base('q6',0); cset(r,COROQ); f=r+r'\ra\Coroq\settings'; os.chmod(f,0o444); rc,o=run(r,z,'coroq','/y'); os.chmod(f,0o666); out+=[('read-only: nothing left behind',os.listdir(r+r'\ra\Coroq')==['settings'] and 'ONE MORE STEP' in o)]
    r,z=base('q7',0); old=r+r'\home\old'; w(old+r'\ViceHookCoroq.dll'); w(old+r'\Kerosene\settings.ini','mine'); cset(r,dict(COROQ,scriptHooks=[old+r'\ViceHookCoroq.dll'])); rc,o=run(r,z,'coroq','/y'); out+=[('settings of an older place kept',open(r+r'\la\Coroq\kerosene\Kerosene\settings.ini').read()=='mine' and has(old+r'\Kerosene\settings.ini'))]
    return out
def feed(r):
    import zipfile,hashlib
    f=r+r'\feed'; v='0.15.0-alpha'; names=[]
    for l,n in ((0,'victory-darner'),(1,'larp')):
        d=f+r'\p%d'%l; zipd(d,l); names.append('Kerosene-%s-%s.zip'%(v,n))
        for x in ('install.bat','update.bat'):
            b=open(d+'\\'+x,'rb').read().replace(b'{VERSION}',v.encode()); w(d+'\\'+x,b); w(d+r'\mods\Kerosene'+('\\updater' if x[0]=='i' else '')+'\\'+x,b)
        with zipfile.ZipFile(f+'\\'+names[-1],'w') as Z:
            for a,_,fs in os.walk(d):
                for x in fs: Z.write(a+'\\'+x,os.path.relpath(a+'\\'+x,d))
    s='Kerosene-%s-SHA256SUMS.txt'%v; w(f+'\\'+s,''.join(hashlib.sha256(open(f+'\\'+n,'rb').read()).hexdigest()+'  '+n+'\r\n' for n in names)); names.append(s)
    w(f+r'\github.json',json.dumps([{'tag_name':'v'+v,'draft':False,'prerelease':False,'assets':[{'name':n,'size':os.path.getsize(f+'\\'+n),'browser_download_url':f+'\\'+n} for n in names]}]))
def update(r,bat,*a,cwd=None):
    c='""'+bat+'" '+' '.join('"%s"'%x if '\\' in x else x for x in a)+' /nopause"'
    p=subprocess.run('cmd /d /c '+c,env=env(r,KEROSENE_UPDATE_FEED=r+r'\feed',KEROSENE_UPDATE_PROCS='kerosene-test-game.exe',KEROSENE_TEST_NO_BROWSER='1'),cwd=cwd,input=b'',capture_output=True,timeout=110,creationflags=subprocess.CREATE_NO_WINDOW); return p.returncode,(p.stdout+p.stderr).decode('mbcs')
def aged(m):
    w(m+r'\Kerosene.asi',b'OLD KEROSENE-VERSION:0.14.5-alpha: [Kerosene] Despawn Previous')
@test
def update_darner():
    out=[]; new=lambda m: open(m+r'\Kerosene.asi','rb').read().startswith(b'NEW')
    r,z=base('u1',0); feed(r); h=r+r'\home\Picked'; w(r+r'\la\darner\folders.txt','DARNER_HOME='+h+'\n'); w(h+r'\darner-settings.txt','A=1\n'); K_=h+r'\mods\Kerosene'; aged(h+r'\mods'); w(h+r'\mods\ViceHook.dll','old'); w(K_+r'\settings.ini','mine'); w(r+r'\la\Kerosene\installs.txt','darner|vd|darner|'+h+'\\mods\r\n')
    for x,y in (('update.bat','update.bat'),('install.bat','updater\\install.bat')): os.makedirs(K_+r'\updater',exist_ok=True); shutil.copy(r+'\\feed\\p0\\'+x,K_+'\\'+y)
    rc,o=update(r,K_+r'\update.bat','/y',cwd=K_); out+=[('run from the old folder itself',rc==0 and 'FAILED' not in o and 'cannot find' not in o and new(r+r'\la\darner\mods') and new(h+r'\mods') and has(K_+r'\update.bat') or print(o))]
    rc,o=update(r,K_+r'\update.bat','/check',cwd=K_); out+=[('then up to date',rc==0 and 'older' not in o.lower().replace('older than','') or print(o))]
    return out
@test
def update_nerr():
    r,z=base('u2',1); feed(r); d=r+r'\home\N'; nerr7(d); R=d+r'\runtime'; aged(R+r'\mods'); w(R+r'\mods\ViceHook.dll','old'); K_=R+r'\mods\Kerosene'; w(K_+r'\settings.ini','mine'); os.makedirs(K_+r'\updater')
    for x,y in (('update.bat','update.bat'),('install.bat','updater\\install.bat')): shutil.copy(r+'\\feed\\p1\\'+x,K_+'\\'+y)
    w(r+r'\la\Kerosene\installs.txt','Nerr|larp|'+R+'|'+R+'\\mods\r\n'); rc,o=update(r,K_+r'\update.bat','/y',cwd=K_)
    out=[('moved to its new folder, said right',rc==0 and 'FAILED' not in o and 'Nerr 7' in o and 'menu F11' in o and has(R+r'\kerosene\Kerosene.asi') and 'trainer = kerosene' in open(R+r'\options.ini').read() or print(o))]
    rc,o=update(r,r+r'\la\none' if 0 else R+r'\kerosene\Kerosene\update.bat','/check'); out+=[('one copy left, up to date',rc==0 and o.count('Nerr')>=1 and '0.14.5' not in o or print(o))]
    return out
@test
def update_more_better_9():
    out=[]
    for n,kind in (('v1','larp-more-better'),('v2','LARP-More-Better'),('v3','larp')):  # as install.bat, the app and an older install.bat note it
        r,z=base(n,1); feed(r); d=r+r'\home\Moon (1)\LarpMoreBetter-0.9.1'; lmb9(d); H=d+r'\mods'; aged(H); w(H+r'\ViceHook.dll','old'); w(H+r'\Kerosene\settings.ini','mine'); w(d+r'\xinput1_4.dll','LOADER')
        w(r+r'\la\Kerosene\installs.txt',kind+'|larp|'+d+'|'+H+'\r\n'); rc,o=update(r,r+r'\feed\p1\update.bat','/check'); out+=[(n+' /check changes nothing',has(d+r'\xinput1_4.dll') and 'mine'==open(H+r'\Kerosene\settings.ini').read())]
        rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[(n+' updated, loader out, settings kept',rc==0 and 'Updated ' in o and 'FAILED' not in o and not has(d+r'\xinput1_4.dll') and not has(d+r'\bin\xinput1_4.dll') and open(H+r'\Kerosene\settings.ini').read()=='mine' and open(H+r'\Kerosene.asi','rb').read()==open(r+r'\feed\p1\mods\Kerosene.asi','rb').read() or print(o))]
    # its folder named to update.bat, without Kerosene in it yet
    r,z=base('v4',1); feed(r); d=r+r'\home\LMB'; lmb9(d,False); rc,o=update(r,r+r'\feed\p1\update.bat',d,'/y'); out+=[('named, not installed yet',rc==0 and has(d+r'\mods\Kerosene.asi') and not has(d+r'\bin\xinput1_4.dll') or print(o))]
    return out
@test
def update_knows_no_place():
    # the installer beside update.bat is older than the emulator's new layout: the newest release's looks too (#570)
    out=[]; blind=open(K+r'\release\install.bat','rb').read().replace(b':is_lmb9\r\n',b':is_lmb9\r\nexit /b 1\r\n'); assert blind.count(b':is_lmb9\r\nexit')==1
    def made(n):
        r,z=base(n,1); feed(r); d=r+r'\home\LarpMoreBetter-0.9.1'; lmb9(d); H=d+r'\mods'; aged(H); w(H+r'\Kerosene\settings.ini','mine'); shutil.copy(r+r'\feed\p1\update.bat',H+r'\Kerosene\update.bat'); w(H+r'\Kerosene\updater\install.bat',blind); return r,d,H
    new=lambda H: open(H+r'\Kerosene.asi','rb').read().startswith(b'NEW')
    r,d,H=made('w1'); rc,o=update(r,H+r'\Kerosene\update.bat','/check'); out+=[('/check downloads nothing',rc==1 and 'Downloading' not in o and not new(H) or print(o))]
    rc,o=update(r,H+r'\Kerosene\update.bat','/y',cwd=H+r'\Kerosene'); out+=[('found by the newest installer',rc==0 and 'Looking again' in o and 'FAILED' not in o and new(H) and open(H+r'\Kerosene\settings.ini').read()=='mine' or print(o))]
    r,d,H=made('w2'); rc,o=update(r,H+r'\Kerosene\update.bat',d,'/y'); out+=[('its folder named',rc==0 and new(H) or print(o))]
    r,d,H=made('w3'); w(r+r'\home\docs\a.txt'); rc,o=update(r,H+r'\Kerosene\update.bat',r+r'\home\docs','/y'); out+=[('another folder is still refused',rc==1 and "isn't a folder Kerosene installs into" in o and not new(H) and not has(r+r'\home\docs\mods') or print(o))]
    r,d,H=made('w4'); os.remove(r+r'\feed\Kerosene-0.15.0-alpha-larp.zip'); rc,o=update(r,H+r'\Kerosene\update.bat','/y'); out+=[('no download: says so, changes nothing',rc==1 and "Couldn't find Kerosene" in o and not new(H) or print(o))]
    r,z=base('w5',1); feed(r); rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('the newest one itself looks once',rc==1 and 'Downloading' not in o or print(o))]
    return out
@test
def vodka_continued():
    # 0.15.5, against 1.1.3: its own SDL3.dll and launcher, unpacked over a Vodka folder, VISE's xinput1_4.dll, and update.bat
    out=[]
    for n,x in (('c1',r'\vodka-continued-launcher.exe'),('c2 (x) & y','')):
        r,z=base('v'+n,1); d=r+r'\home\VC'+n; w(d+r'\vodka-continued.exe',b'MZ PlayStation pad connected'); w(d+r'\vodka-continued-launcher.exe'); w(d+r'\SDL3.dll',b'THEIRS'); w(d+r'\vodka.exe'); rc,o=run(r,z,d+x,'/y')
        out+=[(n+' in',rc==0 and has(d+r'\mods\Kerosene.asi') and open(d+r'\xinput1_4.dll','rb').read()==b'LOADER' and 'beside vodka-continued.exe' in o or print(o)),(n+' its SDL3.dll stays',open(d+r'\SDL3.dll','rb').read()==b'THEIRS'),(n+' listed once, by name',(lambda t: t.count('KEROSENE-INSTALL|')==1 and '|Vodka Continued|larp|'+d+'|' in t)(run(r,z,'/list')[1]))]
    r,z=base('vv',1); d=r+r'\home\VC'; w(d+r'\vodka-continued.exe'); w(d+r'\xinput1_4.dll',b'VISE'); w(d+r'\vise_core.dll'); rc,o=run(r,z,d,inp='N'); out+=[("VISE's loader stays on No",'Quit Game' in o and open(d+r'\xinput1_4.dll','rb').read()==b'VISE' and not has(d+r'\mods\Kerosene.asi') or print(o))]
    rc,o=run(r,z,d,inp='Y'); out+=[('and is saved on Yes',rc==0 and open(d+r'\xinput1_4.dll','rb').read()==b'LOADER' and any(open(os.path.join(p_,f),'rb').read()==b'VISE' for p_,_,fs in os.walk(d+r'\Kerosene-backup') for f in fs) or print(o))]
    r,z=base('vu',1); feed(r); d=r+r'\home\VC'; w(d+r'\vodka-continued.exe'); H=d+r'\mods'; aged(H); w(H+r'\Kerosene\settings.ini','mine'); w(d+r'\xinput1_4.dll',b'LOADER')
    shutil.copy(K+r'\release\update.bat',H+r'\Kerosene\update.bat'); w(H+r'\Kerosene\updater\install.bat',open(K+r'\release\install.bat','rb').read()); rc,o=update(r,H+r'\Kerosene\update.bat','/y',cwd=H+r'\Kerosene')
    out+=[('its own update.bat',rc==0 and 'Vodka Continued' in o and open(H+r'\Kerosene.asi','rb').read().startswith(b'NEW') and open(H+r'\Kerosene\settings.ini').read()=='mine' or print(o))]
    return out
@test
def update_rest():
    out=[]
    r,z=base('u3!x',1); feed(r); cset(r,COROQ); H=r+r'\la\Coroq\kerosene'; run(r,z,'coroq','/y'); aged(H); rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('Coroq, ! in the path',rc==0 and 'Updated Coroq' in o and 'ONE MORE' not in o or print(o))]
    r,z=base('u4',1); feed(r); H=r+r'\la\Coroq\kerosene'; cset(r,COROQ); run(r,z,'coroq','/y'); aged(H); os.remove(r+r'\ra\Coroq\settings'); rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('a step left is said at the end',o.count('ONE MORE STEP')>=2 and 'Not finished yet' in o[o.rfind('====='):] or print(o))]
    r,z=base('u5',1); feed(r); d=r+r'\home\SHADDER-v12.0'; E=d+r'\engine'; w(d+r'\Shadder.exe'); w(E+r'\shadder-v12-engine.exe'); w(E+r'\larp.exe'); rc,o=run(r,z,d,'/y'); m=E+r'\mods'; ok=has(m+r'\Kerosene.asi')
    if ok: os.remove(m+r'\Kerosene.asi')
    a=run(r,z,'/list')[1]; out+=[('SHADDER whose .asi its Play took out is found',ok and '|SHADDER|' in a or print(rc,o,a))]
    return out
@test
def suspect_all():
    out=[]; HK=lambda r,n='Suspect': r+r'\la\%s\mods\Kerosene.asi'%n
    for larp in (0,1):
        r,z=base('su%d'%larp,larp); w(r+r'\la\Suspect\launcher\config.json','{}'); rc,o=run(r,z,'suspect','/y'); H=r+r'\la\Suspect\mods'
        out+=[('in',rc==0 and all(has(H+'\\'+f) for f in ('Kerosene.asi','ViceHook.dll',r'Kerosene\banner.png')) and 'F6 with Suspect Native' in o or print(o)),('no loader',not has(r+r'\la\Suspect\xinput1_4.dll'))]
        rc,o=run(r,z,'/list'); out+=[('listed','KEROSENE-INSTALL|Suspect|any|suspect|'+H+'|' in o or print(o))]
        for a in ('suspect',H,r+r'\la\Suspect'): rc,o=run(r,z,'/which',a); out+=[('which '+a[-8:],'|Suspect|any|suspect|'+H+'|' in o or print(o))]
        r,z=base('sf%d'%larp,larp); w(r+r'\la\Suspect\launcher\config.json','{}'); rc,o=run(r,z,'/y'); out+=[('found by itself',rc==0 and has(HK(r)) or print(o))]
        for n,exe in (('sa','Suspect-Launcher.exe'),('sb ^&(q)','Suspect-Launcher (1).exe'),('sc','suspect-native.exe')):
            r,z=base(n+str(larp),larp); d=r+r'\home\get'; w(d+'\\'+exe)
            for i,a in enumerate((d,d+'\\'+exe)): shutil.rmtree(r+r'\la\Suspect',ignore_errors=True); rc,o=run(r,z,a,'/y'); out+=[(n+' given %d'%i,rc==0 and has(HK(r)) or print(o))]
    r,z=base('sd',0); d=r+r'\home\get'; w(d+r'\Suspect-Launcher.exe'); w(d+r'\darner.exe'); rc,o=run(r,z,d,'/y'); out+=[('darner beside it is meant',rc==0 and has(HK(r,'darner')) and not has(HK(r)) or print(o))]
    # where its data folder is
    r,z=base('se',0); f=r+r'\far away'; os.makedirs(f); w(r+r'\la\Suspect\home.txt',b'\xef\xbb\xbf'+f.encode()+b'\r\n'); rc,o=run(r,z,'suspect','/y'); out+=[('the folder home.txt names',rc==0 and has(f+r'\mods\Kerosene.asi') and not has(HK(r)) or print(o))]
    r,z=base('sg',0); w(r+r'\la\Suspect\home.txt','Z:\\gone'); rc,o=run(r,z,'suspect','/y'); out+=[('one that is not there: stops',rc==1 and "can't use that folder" in o and not has(HK(r)) or print(o)),('and is not found by itself',run(r,z,'/y')[0]==1)]
    r,z=base('sh',0); rc,o=run(r,z,'suspect','/y',SUSPECT_HOME=r+r'\own'); out+=[('SUSPECT_HOME',rc==0 and has(r+r'\own\mods\Kerosene.asi') or print(o))]
    r,z=base('si',0); os.makedirs(r+r'\la\VIctorySuspect\versions'); rc,o=run(r,z,'suspect','/y'); out+=[('the older name',rc==0 and has(HK(r,'VIctorySuspect')) or print(o))]
    r,z=base('sj',0); os.makedirs(r+r'\la\VIctorySuspect\versions'); os.makedirs(r+r'\la\Suspect\native'); w(r+r'\la\Suspect\launcher\home.lock'); rc,o=run(r,z,'suspect','/y'); out+=[('both, the new one in use',rc==0 and has(HK(r)) and not has(HK(r,'VIctorySuspect')) or print(o))]
    r,z=base('sk',0); os.makedirs(r+r'\la\VIctorySuspect\data'); os.makedirs(r+r'\la\Suspect'); rc,o=run(r,z,'suspect','/y'); out+=[('both, the older one has the saves',rc==0 and has(HK(r,'VIctorySuspect')) or print(o))]
    r,z=base('sl',0); H=r+r'\la\Suspect\mods'; w(H+r'\Kerosene.asi.disabled'); w(H+r'\theirs.asi.disabled'); rc,o=run(r,z,'suspect','/y'); out+=[('switched off: on again, others left',rc==0 and has(HK(r)) and not has(H+r'\Kerosene.asi.disabled') and has(H+r'\theirs.asi.disabled') or print(o))]
    return out
@test
def leila_all():
    out=[]
    for larp in (0,1):
        r,z=base('le%d'%larp,larp); w(r+r'\ra\Leila\config.json','{}'); rc,o=run(r,z,'/y'); H=r+r'\la\Leila\mods'
        out+=[('found by itself',rc==0 and has(H+r'\Kerosene.asi') and has(H+r'\ViceHook.dll') and 'menu with F3' in o or print(o))]
        rc,o=run(r,z,'/list'); out+=[('listed','KEROSENE-INSTALL|Leila|any|leila|'+H+'|' in o or print(o))]
        for n,exe in (('lea','leila.exe'),('leb ^&(q)','leila (1).exe')):
            r,z=base(n+str(larp),larp); d=r+r'\home\get'; w(d+'\\'+exe); H=r+r'\la\Leila\mods'
            for i,a in enumerate((d,d+'\\'+exe,'leila')): shutil.rmtree(r+r'\la\Leila',ignore_errors=True); rc,o=run(r,z,a,'/y'); out+=[(n+' given %d'%i,rc==0 and has(H+r'\Kerosene.asi') or print(o))]
    r,z=base('lec',0); I=r+r'\my games\Leila'; w(r+r'\ra\Leila\config.json',json.dumps({'installDir':I})); w(I+r'\engines\mods\Kerosene.asi',b'OLD KEROSENE-VERSION:0.14.0-alpha:'); w(I+r'\engines\abc\mods\other.asi'); rc,o=run(r,z,'leila','/y')
    out+=[('a copy Leila loads first is updated too',rc==0 and open(I+r'\engines\mods\Kerosene.asi','rb').read().startswith(b'NEW') and has(r+r'\la\Leila\mods\Kerosene.asi') and not has(I+r'\engines\abc\mods\Kerosene.asi') or print(o))]
    r,z=base('led',0); w(r+r'\ra\Leila\config.json','{broken'); rc,o=run(r,z,'leila','/y'); out+=[('a broken settings file does not matter',rc==0 and has(r+r'\la\Leila\mods\Kerosene.asi') or print(o))]
    r,z=base('lef',0); w(r+r'\ra\Leila\config.json','{}'); w(r+r'\la\Suspect\launcher\x'); cset(r,COROQ); rc,o=run(r,z,inp='1A'); out+=[('all three from the list',all(has(r+'\\la\\'+p+r'\Kerosene.asi') for p in (r'Leila\mods',r'Suspect\mods',r'Coroq\kerosene')) or print(o))]
    r,z=base('leg',0); feed(r)
    for a,H in (('leila',r+r'\la\Leila\mods'),('suspect',r+r'\la\Suspect\mods')): run(r,z,a,'/y'); aged(H)
    rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('update.bat',rc==0 and 'Updated Leila' in o and 'Updated Suspect' in o and 'F3' in o and all(open(r+'\\la\\'+n+r'\mods\Kerosene.asi','rb').read().startswith(b'NEW') for n in ('Leila','Suspect')) or print(o))]
    return out
@test
def shadder_native():
    r,z=base('sn',1); d=r+r'\home\SHADDER-Native'; E=d+r'\engine'; w(d+r'\Shadder.exe')
    for f in ('shadder-native.exe','shadder-classic.exe',r'nort\shadder-nort-engine.exe',r'mods\Kerosene.asi',r'mods-optional\Kerosene.asi',r'mods-optional\ViceHook.dll'): w(E+'\\'+f,b'OLD')
    rc,o=run(r,z,'/y'); I=d+r'\shadder-native.ini'
    out=[('found and in',rc==0 and all(open(E+'\\'+m+r'\Kerosene.asi','rb').read().startswith(b'NEW') for m in ('mods','mods-optional')) or print(o)),('its own settings file',has(I) and 'ModMenu=kerosene' in open(I).read() and len([f for f in os.listdir(d) if f.endswith('.ini')])==1 or print(os.listdir(d)))]
    rc,o=run(r,z,'/which',E+r'\mods'); return out+[('which','|SHADDER|larp|'+d+'|' in o or print(o))]
@test
def gimzzy_v6():
    r,z=base('gz',1); d=r+r'\far\Gimzzy ^&(x)'; w(d+r'\bin\larp.exe',b'larp xinput1_4.dll'); w(r+r'\la\Gimzzy-Launcher\install.txt',b'\xef\xbb\xbf'+d.encode()); rc,o=run(r,z,'/y'); out=[('found by its setup\'s note',rc==0 and has(d+r'\mods\Kerosene.asi') and has(d+r'\bin\xinput1_4.dll') or print(o))]
    r,z=base('gy',1); w(r+r'\la\Gimzzy-Launcher\install.txt','Z:\\gone'); rc,o=run(r,z,'/y'); return out+[('a folder that is gone is passed over',rc==1 and "Couldn't find" in o or print(o))]
@test
def own_folders():
    # clancy-larp, Mandy, vcrr, Kestrel Next, ReVIve: %LOCALAPPDATA%\\<theirs>\\mods, by word, program, folder and by itself
    out=[]
    for i,(word,name,home,exe,starter,key) in enumerate((('clancy','clancy-larp','clancy',r'bin\clancy.exe','Clancy Launcher.exe','F4, or F6'),('mandy','Mandy','leonida','leonida.exe','mandy-launcher.exe','F2'),('vcrr','vcrr','vcrr',r'bin\vcrr.exe','vcrr-launcher.exe','F4'),
            ('kestrel','Kestrel Next','kestrel-next','kestrel-next.exe','start-kestrel-next.cmd','F4'),('revive','ReVIve','VictoryX','revive-runtime.exe','revive.exe','F4'))):
        larp=i%2; r,z=base('ow%d ^&(x)'%i,larp); d=r+r'\home\Games\it'; w(d+'\\'+exe); w(d+'\\'+starter); H=r+'\\la\\'+home+r'\mods'
        for n,a in enumerate((word,d,d+'\\'+exe,d+'\\'+starter,H)):
            if n<4: shutil.rmtree(r+'\\la\\'+home,ignore_errors=True)
            rc,o=run(r,z,a,'/y'); out+=[(word+' given %d'%n,rc==0 and has(H+r'\Kerosene.asi') and has(H+r'\ViceHook.dll') and 'menu with '+key in o and not has(d+r'\mods') or print(o))]
        rc,o=run(r,z,'/list'); out+=[(word+' listed','KEROSENE-INSTALL|'+name+'|any|'+word+'|'+H+'|' in o or print(o))]
        rc,o=run(r,z,'/which',d); out+=[(word+' which','|'+name+'|any|'+word+'|' in o or print(o))]
        r,z=base('ox%d'%i,larp); w(r+'\\la\\'+home+r'\data\x'); rc,o=run(r,z,'/y'); out+=[(word+' found by its folder',rc==0 and has(r+'\\la\\'+home+r'\mods\Kerosene.asi') or print(o))]
        r,z=base('oy%d ^&(x)'%i,1); d=r+r'\home\Games\it'; w(d+'\\'+exe); M=d+r'\mods'; w(M+r'\Kerosene.asi',b'OLD KEROSENE-VERSION:0.14.0-alpha:'); w(M+r'\ViceHook.dll'); rc,o=run(r,z,'/y')
        out+=[(word+' found by its program, and the copy it loads first is updated',rc==0 and has(r+'\\la\\'+home+r'\mods\Kerosene.asi') and open(M+r'\Kerosene.asi','rb').read().startswith(b'NEW') or print(o))]
    r,z=base('oz',1); feed(r)
    for a in ('clancy','mandy'): run(r,z,a,'/y')
    for h in ('clancy','leonida'): aged(r+'\\la\\'+h+r'\mods')
    rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('update.bat',rc==0 and 'Updated clancy-larp' in o and 'Updated Mandy' in o or print(o))]
    r,z=base('oq',1); d=r+r'\home\larp'; w(d+r'\bin\larp.exe'); w(r+r'\la\clancy\x\y'); rc,o=run(r,z,inp='1A'); out+=[('larp and clancy-larp together',has(d+r'\bin\xinput1_4.dll') and has(d+r'\mods\Kerosene.asi') and has(r+r'\la\clancy\mods\Kerosene.asi') and not has(r+r'\la\clancy\bin') or print(o))]
    return out
@test
def any_other():
    out=[]; E=b'MZ..XINPUT1_4.dll..xgameruntime.dll..'
    for i,sub in enumerate(('','\\bin')):
        r,z=base('ao%d ^&(x)'%i,1); d=r+r'\home\far\Fork ^&(y)'; w(d+sub+r'\fork.exe',E); w(d+r'\launcher.exe',b'MZ xinput1_4.dll'); rc,o=run(r,z,d,'/y')
        out+=[('%d in'%i,rc==0 and has(d+r'\mods\Kerosene.asi') and open(d+sub+r'\xinput1_4.dll','rb').read()==b'LOADER' and 'the message at the start' in o or print(o))]
        rc,o=run(r,z,'/list'); out+=[('%d listed'%i,'KEROSENE-INSTALL|fork|larp|'+d+sub+'|'+d+r'\mods|' in o or print(o))]
        feed(r); aged(d+r'\mods'); rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('%d updated'%i,rc==0 and 'Updated fork' in o and open(d+r'\mods\Kerosene.asi','rb').read().startswith(b'NEW') or print(o))]
    r,z=base('aen',1); d=r+r'\home\far\it'; w(d+r'\engine\fork.exe',E); w(d+r'\it.exe',b'MZ xinput1_4.dll'); rc,o=run(r,z,d,'/y'); out+=[('in an engine folder',rc==0 and has(d+r'\engine\xinput1_4.dll') and has(d+r'\engine\mods\Kerosene.asi') or print(o))]
    for n,b in (('a launcher window',b'MZ xinput1_4.dll'),('no xinput',b'MZ xgameruntime')):
        r,z=base('ap'+n[-3:],1); d=r+r'\home\far\it'; w(d+r'\it.exe',b); rc,o=run(r,z,d,'/y'); out+=[(n+': stops',rc==1 and not has(d+r'\mods') or print(o))]
    r,z=base('aq',1); d=r+r'\home\far\it'; w(d+r'\it.exe',E); w(d+r'\xinput1_4.dll',b'VISE'); w(d+r'\vise_core.dll'); rc,o=run(r,z,d,inp='N'); out+=[('another loader stays on No',open(d+r'\xinput1_4.dll','rb').read()==b'VISE' and not has(d+r'\mods') or print(o))]
    r,z=base('ar',0); d=r+r'\home\far\it'; w(d+r'\it.exe',E); rc,o=run(r,z,d,'/y'); out+=[('the other zip says so',rc==1 and 'larp.zip' in o and not has(d+r'\mods') or print(o))]
    r,z=base('as',1); w(r+r'\home\Desktop\it\it.exe',E); rc,o=run(r,z,'/y'); out+=[('never by itself',rc==1 or print(o))]
    return out
if len(sys.argv)>1: T=[f for f in T if _re.search(sys.argv[1],f.__name__)]
F=0;P=0
with cf.ThreadPoolExecutor(8) as ex:
    for f,x in zip(T,ex.map(lambda f:f(),T)):
        for n,ok in x: P+=bool(ok); F+=not ok; ok or print('FAIL',f.__name__,n)
print(P,'passed',F,'failed')
if not F: shutil.rmtree(B,ignore_errors=True)
sys.exit(1 if F else 0)
