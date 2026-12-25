# Tests for release/install.bat and update.bat with the launchers added in 0.15.0: DarlingLucia, Nerr 7, VIctory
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
    e={k_:v for k_,v in os.environ.items() if not k_.upper().startswith('DARNER')}
    for n in ('la','ra','home','tmp'): os.makedirs(r+'\\'+n,exist_ok=True)
    e.update(LOCALAPPDATA=r+r'\la',APPDATA=r+r'\ra',USERPROFILE=r+r'\home',TEMP=r+r'\tmp',TMP=r+r'\tmp',ONEDRIVE='',KEROSENE_LARP_SEARCH=r+r'\home',KEROSENE_TEST_CLOSED='1',KEROSENE_TEST_OTHER_PADS='0',PATH=r'C:\Windows\System32;C:\Windows;C:\Windows\System32\WindowsPowerShell\v1.0'); e.pop('NoDefaultCurrentDirectoryInExePath',None); e.update(k); return e
# Each run has a console of its own: the one this was started from may be on another code page (the release script's is on
# UTF-8), which changes what install.bat can pass on. cp: the code page to run it with.
def run(r,z,*a,inp=None,cp=None,**k):
    c='"'+('chcp %d >nul & '%cp if cp else '')+'"'+z+'\\install.bat" '+' '.join('"%s"'%x if ' ' in x or '\\' in x else x for x in a)+' /nopause"'
    p=subprocess.run('cmd /d /c '+c,env=env(r,**k),input=(inp or '').encode(),capture_output=True,timeout=110,creationflags=subprocess.CREATE_NO_WINDOW); return p.returncode,p.stdout.decode('mbcs')
LU={'allowNativeMods':False,'appearance':{'blurPx':14},'cacheDir':'','dataDir':'','revision':639337702944930666,'zz':'Ã©'}
def lucia(d,portable=True,**k):
    w(d+r'\DarlingLucia Launcher.exe'); w(d+r'\bin\DarlingLucia.exe'); w(d+r'\bin\victory.exe')
    if portable: w(d+r'\portable.txt'); w(d+r'\Data\launcher-settings.json',json.dumps(dict(LU,**k),ensure_ascii=False,indent=2))
T=[]
def test(f): T.append(f); return f
def base(n,larp): r=os.path.join(B,n); z=r+r'\zip'; zipd(z,larp); return r,z
def has(p): return os.path.exists(p)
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
    r,z=base('f2',0); d=r+r'\home\Desktop\DL'; lucia(d); os.makedirs(r+r'\la\victory'); os.makedirs(r+r'\la\darner'); rc,o=run(r,z,inp='1A'); out+=[('vd: all three',all(os.path.exists(x) for x in (d+r'\Data\Mods\Kerosene.asi',r+r'\la\victory\mods\Kerosene.asi',r+r'\la\darner\mods\Kerosene.asi')) or print(o))]
    r,z=base('f3',0); d=r+r'\home\Desktop\DL'; lucia(d); os.makedirs(r+r'\la\victory'); rc,o=run(r,z,'/y'); out+=[('vd /y: VIctory as before',has(r+r'\la\victory\mods\Kerosene.asi') and not has(d+r'\Data\Mods'))]
    r,z=base('f4',1); d=r+r'\home\DL'; e=r+r'\home\DL2'; lucia(d); lucia(e); rc,o=run(r,z,inp='1A'); out+=[('larp: both',has(d+r'\Data\Mods\Kerosene.asi') and has(e+r'\Data\Mods\Kerosene.asi') or print(o))]
    r,z=base('f5',0); d=r+r'\home\Desktop\DL'; lucia(d); rc,o=run(r,z,inp='1N'+d+'\r\n'); out+=[('vd: N asks for a folder','Drag the file' in o and has(d+r'\Data\Mods\Kerosene.asi') or print(o))]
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
@test
def bandaid():
    r,z=base('bz',1); d=r+r'\home\B'; w(d+r'\Bandaid.exe'); w(d+r'\bin\larp.exe'); rc,o=run(r,z,d,'/y'); r2,z2=base('bz2',1); d2=r2+r'\home\B'; w(d2+r'\Bandaid.exe'); w(d2+r'\bin\larp.exe'); rc2,o2=run(r2,z2,d2+r'\Bandaid.exe','/y'); a=run(r,z,'/list')[1]
    return [('zip layout',rc==0 and os.path.exists(d+r'\mods\Kerosene.asi') and os.path.exists(d+r'\bin\xinput1_4.dll') and not os.path.exists(d+r'\xinput1_4.dll')),('exe dragged',rc2==0 and os.path.exists(d2+r'\bin\xinput1_4.dll')),('list','|bandaid|larp|'+d+'|' in a or print(a)),('no cargo text','cargo' not in o)]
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
        r,z=base('v'+x[:9],1); d=r+r'\home\V'; w(d+'\\'+x); rc,o=run(r,z,d+'\\'+x,'/y'); out+=[(n+' in',rc==0 and has(d+r'\mods\Kerosene.asi') and has(d+r'\xinput1_4.dll')),(n+' list','|'+n+'|larp|'+d+'|' in run(r,z,'/list')[1])]
    r,z=base('vA',1); d=r+r'\la\vodka-continued'; w(d+r'\vodka-continued.exe'); rc,o=run(r,z,'/y'); out+=[('Americas Launcher folder found',rc==0 and has(d+r'\mods\Kerosene.asi'))]
    r,z=base('vD',1); d=r+r'\la\AmericasLauncher\sources\vodka\target\release'; w(d+r'\vodka.exe'); w(d+r'\deps\vodka.exe'); rc,o=run(r,z,d+r'\deps','/y'); out+=[('deps: the folder above',rc==0 and has(d+r'\mods\Kerosene.asi') and not has(d+r'\deps\mods'))]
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
def update_rest():
    out=[]
    r,z=base('u3!x',1); feed(r); d=r+r'\home\DL'; lucia(d); H=d+r'\Data\Mods'; run(r,z,d,'/y'); aged(H); rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('! in the path',rc==0 and 'Updated DarlingLucia' in o and 'ONE MORE' not in o or print(o))]
    r,z=base('u4',1); feed(r); d=r+r'\home\DL'; lucia(d); H=d+r'\Data\Mods'; run(r,z,d,'/y'); aged(H); os.remove(d+r'\Data\launcher-settings.json'); rc,o=update(r,r+r'\feed\p1\update.bat','/y'); out+=[('a step left is said at the end',o.count('ONE MORE STEP')>=2 and 'Not finished yet' in o[o.rfind('====='):] or print(o))]
    r,z=base('u5',1); feed(r); d=r+r'\home\SHADDER-v12.0'; E=d+r'\engine'; w(d+r'\Shadder.exe'); w(E+r'\shadder-v12-engine.exe'); w(E+r'\larp.exe'); rc,o=run(r,z,d,'/y'); m=E+r'\mods'; ok=has(m+r'\Kerosene.asi')
    if ok: os.remove(m+r'\Kerosene.asi')
    a=run(r,z,'/list')[1]; out+=[('SHADDER whose .asi its Play took out is found',ok and '|SHADDER|' in a or print(rc,o,a))]
    return out
if len(sys.argv)>1: T=[f for f in T if _re.search(sys.argv[1],f.__name__)]
F=0;P=0
with cf.ThreadPoolExecutor(8) as ex:
    for f,x in zip(T,ex.map(lambda f:f(),T)):
        for n,ok in x: P+=bool(ok); F+=not ok; ok or print('FAIL',f.__name__,n)
print(P,'passed',F,'failed')
if not F: shutil.rmtree(B,ignore_errors=True)
sys.exit(1 if F else 0)
