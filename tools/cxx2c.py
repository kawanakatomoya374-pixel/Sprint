#!/usr/bin/env python3
"""C++ (the subset Box2D uses) -> C, from clang's JSON syntax tree. Makes src/lib/box2d.inc:

    python3 tools/cxx2c.py LOVE-11.5-SOURCE/src/libraries src/lib/lib_phys.c > src/lib/box2d.inc

Needs clang. Only the functions reachable from the b2... names in the given C file come out; `// no body` on stderr names functions the
C file supplies itself or that nothing calls. src/lib/lib_phys.c says what the generated text expects to be defined before it."""
import glob, json, os, re, subprocess, sys, tempfile
libs = os.path.abspath(sys.argv[1])
def tree():
    with tempfile.TemporaryDirectory() as d:
        os.mkdir(d + '/common')
        open(d + '/common/Exception.h', 'w').write('namespace love { struct Exception { Exception(const char *, ...) {} }; }\n')
        files = sorted(f for f in glob.glob(libs + '/Box2D/**/*.cpp', recursive=True) if not re.search(r'b2(Rope|Draw|Timer|Settings)\.cpp', f))
        open(d + '/all.cpp', 'w').write(''.join(f'#include "{f}"\n' for f in files))
        r = subprocess.run(['clang', '-x', 'c++', '-std=c++11', '-w', '-I' + d, '-I' + libs, '-Xclang', '-ast-dump=json', '-fsyntax-only', d + '/all.cpp'], stdout=subprocess.PIPE, check=True)
        return json.loads(r.stdout)
def strip(n):
    for k in ('range', 'loc', 'isReferenced', 'isUsed'): n.pop(k, None)
    for c in n.get('inner', []): strip(c)
    return n
def ours(n):
    return n.get('name', '').startswith('b2') or n.get('name') == 'loveAssert' or \
        n['kind'] in ('CXXMethodDecl', 'CXXConstructorDecl', 'CXXDestructorDecl', 'VarDecl', 'FunctionDecl') and 'b2' in n.get('mangledName', '')
top = [strip(n) for n in tree()['inner'] if ours(n)]
rootsrc = open(sys.argv[2]).read()
VAL={'b2Vec2','b2Vec3','b2Rot','b2Transform','b2Mat22','b2Mat33','b2Sweep','b2AABB','b2Filter','b2ContactID','b2ContactFeature','b2Pair','b2RayCastInput'}
SCAL={'float','int','bool','float32','int32','uint32','uint16','int16','uint8','unsigned int','signed int'}
byid={}; recs={}; recorder=[]; funcs={}; order=[]; owner={}; canon={}; enumc={}; statics={}; typedefs={}
def cn(n): return re.sub(r'<.*>','',n).replace('::','_')
def isinst(n): return any(c.get('kind')=='TemplateArgument' for c in n.get('inner',[]))
def reg(n,cls):
    k=n.get('kind')
    if 'id' in n: byid[n['id']]=n
    if k in('CXXRecordDecl','ClassTemplateSpecializationDecl'):
        name=n.get('name')
        if n.get('isImplicit') and not n.get('inner'): return
        full=(cls+'_' if cls and name else '')+(name or '')
        n['_c']=full
        if name and n.get('completeDefinition') :
            if full not in recs: recs[full]=n; recorder.append(full)
        elif not name:
            n['_c']=cls; 
            for c in n.get('inner',[]): reg(c,cls)
            return
        for c in n.get('inner',[]): reg(c,full)
        return
    if k=='ClassTemplateDecl':
        for c in n.get('inner',[]):
            if c.get('kind')=='ClassTemplateSpecializationDecl': reg(c,cls)
        return
    if k=='FunctionTemplateDecl':
        for c in n.get('inner',[]):
            if c.get('kind') in('FunctionDecl','CXXMethodDecl') and isinst(c): reg(c,cls)
        return
    if k=='EnumDecl':
        for c in n.get('inner',[]):
            if c['kind']=='EnumConstantDecl': enumc[c['id']]=(cls+'_' if cls else '')+c['name']; byid[c['id']]=c
        n['_c']=cls
        return
    if k in('FunctionDecl','CXXMethodDecl','CXXConstructorDecl','CXXDestructorDecl'):
        m=n.get('mangledName') or n['id']
        if k=='CXXConstructorDecl': m=re.sub('C[123]E','C1E',m)
        if k=='CXXDestructorDecl': m=re.sub('D[0123]E','D1E',m)
        if not cls and n.get('parentDeclContextId') in byid: cls=byid[n['parentDeclContextId']].get('_c')
        n['_cls']=cls
        f=funcs.get(m)
        has=any(c.get('kind')=='CompoundStmt' for c in n.get('inner',[]))
        if f is None: funcs[m]={'d':n,'cls':cls,'decl':n,'k':k}; order.append(m)
        else:
            if has: f['d']=n
            if cls and not f['cls']: f['cls']=cls
        canon[n['id']]=m
        for c in n.get('inner',[]):
            if c.get('kind')=='ParmVarDecl': byid[c['id']]=c
        return
    if k=='VarDecl':
        if not cls and n.get('parentDeclContextId') in byid: cls=byid[n['parentDeclContextId']].get('_c')
        n['_c']=(cls+'_' if cls else '')+n['name']
        s=statics.get(n['_c'])
        if s is None or 'init' in n or not cls and n.get('storageClass')!='extern': statics[n['_c']]=n
        return
    if k=='TypedefDecl': typedefs[n['name']]=n
for n in top: reg(n,None)
# parentDeclContextId may appear before class registration order issues: classes come first in headers, fine
def bases(c): 
    r=recs.get(c); return [cn(b['type']['qualType']) for b in r.get('bases',[])] if r else []
def rootof(c):
    while bases(c): c=bases(c)[0]
    return c
def sig(n): return n['name'],re.sub(r' const| override','',re.sub(r'^.*?\(','(',n['type']['qualType'],1))
virt={}  # class -> set(name)
for c in recorder:
    for m in recs[c].get('inner',[]):
        if m.get('virtual') : virt.setdefault(rootof(c),{}).setdefault('dtor' if m['kind']=='CXXDestructorDecl' else 'SayGoodbye_2' if m['name']=='SayGoodbye' and 'b2Fixture' in m['type']['qualType'] else m['name'],m)
def vkey(d): return 'dtor' if d['kind']=='CXXDestructorDecl' else 'SayGoodbye_2' if d['name']=='SayGoodbye' and 'b2Fixture' in d['type']['qualType'] else d['name']
def isvirt(cls,name): return cls and name in virt.get(rootof(cls),{})
# names
used={}
for m in order:
    f=funcs[m]; n=f['decl']; cls=f['cls']
    if n.get('isImplicit') and n['kind']!='CXXConstructorDecl': pass
    b=n['name']
    if n['kind']=='CXXConstructorDecl': b='ctor'
    elif n['kind']=='CXXDestructorDecl': b='dtor'
    elif b.startswith('operator'):
        o=b[8:].strip(); np=sum(c.get('kind')=='ParmVarDecl' for c in n.get('inner',[]))
        b={'+':'add','-':'sub' if np+(1 if cls else 0)>1 else 'neg','*':'mul','==':'eq','!=':'ne','<':'lt','+=':'addto','-=':'subfrom','*=':'mulby','=':'assign','()':'at','[]':'idx'}[o]
        if not cls: b='b2_'+b
    c=(cls+'_' if cls else '')+b
    used[c]=used.get(c,0)+1
    f['n']=c if used[c]==1 else f'{c}_{used[c]}'
    f['params']=[p for p in n.get('inner',[]) if p.get('kind')=='ParmVarDecl']
def T(q,decl=''):
    q=q.strip()
    ref=False
    if q.endswith('&'):
        q=q[:-1].strip(); base=re.sub(r'^const ','',q)
        if q.startswith('const ') and (cn(base) in VAL or base in SCAL): q=base
        else: q=q+' *'
    q=re.sub(r'\bstruct |\bclass |\bconst\b ?','',q).strip()
    m=re.match(r'^(.*?)\s*\(\*\)\s*\((.*)\)$',q)
    if m: return f"{T(m[1])} (*{decl})({', '.join(T(x) for x in m[2].split(',')) if m[2] else 'void'})"
    arr=''
    m=re.match(r'^(.*?)\s*\((.*)\)$',q)
    if m: return f"{T(m[1])}{'' if m[1].endswith('*') else ' '}{decl}({', '.join(T(x) for x in m[2].split(','))})"
    m=re.match(r'^(.*?)\s*((?:\[\d+\])+)$',q)
    if m: q,arr=m[1],m[2]
    m=re.match(r'^((?:const )?)([\w:<>, ]+?)((?:\s*\*\s*(?:const)?)*)$',q)
    if not m: raise Exception('type '+q)
    b=cn(m[2]).strip()
    if b in enumtypes or b in('Type','State'): b='int32'
    s=m[1]+b+(' '+m[3].replace(' ','').replace('const',' const ') if m[3] else '')
    return (s+(' ' if decl and not s.endswith('*') else '')+decl+arr).strip()
enumtypes=set()
def en(n,cls):
    if n.get('kind')=='EnumDecl' and n.get('name'): enumtypes.add((n.get('_c')+'_' if n.get('_c') else '')+n['name']); enumtypes.add(n['name'] if n['name']!='State' and n['name']!='Type' else 'x_')
    for c in n.get('inner',[]): en(c,cls)
for n in top: en(n,None)
enumtypes.discard('x_')
def isptr_param(q):
    q=q.strip()
    if not q.endswith('&'): return False
    q=q[:-1].strip(); base=re.sub(r'^const ','',q)
    return not(q.startswith('const ') and (cn(base) in VAL or base in SCAL))
refs=set(); fdep=None; localref={}; selfname='self'
KW={'near','far'}
def addr(c,lv):
    if c.startswith('(*') and c.endswith(')') and bal(c[2:-1]): return c[2:-1]
    return '&'+c
def bal(s):
    d=0
    for ch in s:
        if ch=='(': d+=1
        elif ch==')':
            d-=1
            if d<0: return False
    return d==0
def pty(n): return n['type']['qualType']
def inner(n): return n.get('inner',[])
def lvalue(n): return n.get('valueCategory')=='lvalue' 
def refval(n): # an lvalue in C++ that C gives as a value (const T& returns)
    while n['kind'] in('ImplicitCastExpr','ParenExpr','ExprWithCleanups','MaterializeTemporaryExpr') and inner(n): 
        n=inner(n)[0]
    if n['kind'] in('CallExpr','CXXMemberCallExpr','CXXOperatorCallExpr'):
        d=calldecl(n)
        if d is None: return False
        r=re.sub(r'\s*\(.*','',d['type']['qualType'])
        return not isptr_param(r) 
    if n['kind']=='MemberExpr' and not n.get('isArrow') and inner(n): return refval(inner(n)[0])
    if n['kind'] in ('CXXConstructExpr','CXXTemporaryObjectExpr'): return True
    return not lvalue(n) and n['kind'] not in('CXXThisExpr',)
def calldecl(n):
    c=inner(n)[0]
    while c['kind'] in('ImplicitCastExpr','ParenExpr'): c=inner(c)[0]
    if c['kind']=='DeclRefExpr': m=canon.get(c['referencedDecl']['id']); return funcs[m]['decl'] if m else None
    if c['kind']=='MemberExpr': m=canon.get(c.get('referencedMemberDecl')); return funcs[m]['decl'] if m else None
def AD(n,q=None): # address of expression n
    c=E(n)
    if refval(n):
        ty=T(re.sub(r'^const ','',n['type']['qualType'])); return f'({ty}[1]){{{c}}}'
    return addr(c,True)
def ARGS(m,args):
    f=funcs[m]; out=[]
    for i,a in enumerate(args):
        if a['kind']=='CXXDefaultArgExpr': a=inner(byid[f['decl_def'][i]['id']] if 0 else [p for p in f['params_def']][i])[0]
        q=f['params'][i]['type']['qualType'] if i<len(f['params']) else ''
        out.append(AD(a) if isptr_param(q) else E(a))
    return out
def use(m):
    fdep.add(m); return funcs[m]['n']
def CALL(m,selfp,args,direct=False):
    f=funcs[m]; d=f['decl']; cls=f['cls']; nm=vkey(d)
    r=re.sub(r'\s*\(.*','',d['type']['qualType'])
    a=ARGS(m,args)
    if cls and selfp is not None and d.get('storageClass')!='static':
        if isvirt(cls,nm):
            rt=rootof(cls)
            sp=selfp if cls==rt else f'({rt} *){selfp}' if re.match(r'^[\w>.\-]+$',selfp) else f'({rt} *)({selfp})'
            if not direct:
                virtused.add(rt)
                bp=f'({sp})' if sp!=selfp else sp
                if sp.startswith('&') : bp=f'({sp})'
                c=f'{bp}->vt->{nm}({", ".join([sp]+a)})'
            else: c=f'{use(m)}({", ".join([sp]+a)})'
        else: c=f'{use(m)}({", ".join([selfp]+a)})'
    else: c=f'{use(m)}({", ".join(a)})'
    if isptr_param(r): return f'(*{c})'
    return c
virtused=set()
def ctor_find(cls,ct,nargs):
    want=re.sub(r'\s*noexcept.*','',ct)
    for m in order:
        f=funcs[m]
        if f['cls']==cls and f['k']=='CXXConstructorDecl' and re.sub(r'\s*noexcept.*','',f['decl']['type']['qualType'])==want: return m
    return None
def ctor_empty(m):
    if m is None: return True
    d=funcs[m]['d']; b=[c for c in inner(d) if c.get('kind')=='CompoundStmt']
    if not b: 
        # implicit: not empty when a member needs one
        cls=funcs[m]['cls']; return not needs_ctor(cls)
    ini=[c for c in inner(d) if c.get('kind')=='CXXCtorInitializer']
    if virt.get(rootof(funcs[m]['cls'])): return False
    return not inner(b[0]) and not any(ctor_init(c,'x') for c in ini)
def needs_ctor(cls):
    if virt.get(rootof(cls)): return True
    for c in inner(recs.get(cls,{})):
        if c.get('kind')=='FieldDecl':
            t=cn(c['type']['qualType'])
            if t in recs:
                m=ctor_find(t,'void ()',0)
                if not ctor_empty(m): return True
    return False
def ctor_init(c,s):
    e=inner(c)[0] if inner(c) else None
    if e is None: return ''
    while e['kind']=='ExprWithCleanups': e=inner(e)[0]
    if 'baseInit' in c:
        b=cn(c['baseInit']['qualType']); m=ctor_find(b,e.get('ctorType',{}).get('qualType','void ()'),0)
        if m is None: return ''
        return f'{use(m)}({", ".join([f"({b} *){s}"]+ARGS(m,inner(e)))});'
    fld=c.get('anyInit',{}).get('name')
    if e['kind']=='CXXConstructExpr':
        t=cn(pty(e))
        if re.search(r'\((const )?'+t+r' &+\)',e['ctorType']['qualType']): return f'{s}->{fld} = {E(inner(e)[0])};'
        if '[' in t: return ''
        m=ctor_find(t,e['ctorType']['qualType'],0)
        if ctor_empty(m): return ''
        return f'{use(m)}({", ".join([f"&{s}->{fld}"]+ARGS(m,inner(e)))});'
    return f'{s}->{fld} = {E(e)};'
def E(n):
    k=n['kind']; I=inner(n)
    if k in('ExprWithCleanups','MaterializeTemporaryExpr','ConstantExpr','CXXBindTemporaryExpr'): return E(I[0])
    if k=='SubstNonTypeTemplateParmExpr': return E(I[-1])
    if k=='ParenExpr':
        c=E(I[0]); return c if re.match(r'^[\w.]+$',c) else f'({c})'
    if k=='ImplicitCastExpr' or k in('CStyleCastExpr','CXXStaticCastExpr','CXXReinterpretCastExpr','CXXFunctionalCastExpr'):
        ck=n.get('castKind')
        if ck in('ConstructorConversion',): return E(I[0])
        if ck in('UncheckedDerivedToBase','DerivedToBase','BaseToDerived'):
            c=E(I[0])
            if n['type']['qualType'].strip().endswith('*'): return f'(({T(pty(n))})({c}))' if not re.match(r'^[\w]+$',c) else f'(({T(pty(n))}){c})'
            return f'(*({T(pty(n))} *){addr(c,1)})'
        if k=='ImplicitCastExpr': return E(I[0])
        if ck=='ToVoid': return f'(void){E(I[0])}'
        if ck=='NoOp' and lvalue(n) : return E(I[0])
        c=E(I[0]); 
        if not re.match(r'^[\w.>\-]+$',c) and not(c.startswith('(') and c.endswith(')') and bal(c[1:-1])): c=f'({c})'
        return f'({T(pty(n))}){c}'
    if k=='DeclRefExpr':
        d=n['referencedDecl']; i=d['id']
        if d['kind']=='EnumConstantDecl': return enumc[i]
        if d['kind'] in('FunctionDecl','CXXMethodDecl'): return use(canon[i]) if i in canon else d['name']
        if i in localref: return f"(*{d['name']})" if localref[i] else d['name']
        if i in byid and '_c' in byid[i] and byid[i]['kind']=='VarDecl': sdep.add(byid[i]['_c']); return byid[i]['_c']
        return d['name']
    if k=='MemberExpr':
        i=n.get('referencedMemberDecl'); d=byid.get(i,{})
        if d.get('kind')=='VarDecl': sdep.add(d['_c']); return d['_c']
        if i in enumc: return enumc[i]
        b=I[0]; nm=n.get('name','')
        if nm=='': return E(b)
        f=E(b)
        if n.get('isArrow') and not (b['kind']=='MemberExpr' and b.get('name','')==''): 
            while f.startswith('(') and f.endswith(')') and bal(f[1:-1]) and re.match(r'^[\w.>\-\[\]]+$',f[1:-1]): f=f[1:-1]
            if f.startswith('&') : return f'{f[1:]}.{nm}'
            if not re.match(r'^[\w.>\-\[\]()]+$',f) : f=f if f.startswith('(') and bal(f[1:-1]) else f'({f})'
            return f'{f}->{nm}'
        if n.get('isArrow'): return f'{f}->{nm}'
        # the anonymous union of an arrow member
        if b['kind']=='MemberExpr' and b.get('name','')=='' and b.get('isArrow'): return f'{f}->{nm}'
        m=re.match(r'^\(\*(\w+)\)$',f)
        if m: return f'{m[1]}->{nm}'
        return f'{f}.{nm}'
    if k=='CXXThisExpr': return selfname
    if k=='IntegerLiteral': return n['value']+('U' if 'unsigned' in pty(n) or 'uint' in pty(n) else '')
    if k=='FloatingLiteral':
        v=n['value']
        if not re.search('[.eE]',v): v+='.0'
        return v+('f' if n['type'].get('desugaredQualType',pty(n)) in('float','const float') or pty(n)=='float' else '')
    if k=='CXXBoolLiteralExpr': return 'true' if n['value'] else 'false'
    if k=='StringLiteral': return n['value']
    if k in('GNUNullExpr','CXXNullPtrLiteralExpr'): return 'NULL'
    if k in('BinaryOperator','CompoundAssignOperator'):
        return f"{E(I[0])} {n['opcode']} {E(I[1])}" if n['opcode']!=',' else f"{E(I[0])}, {E(I[1])}"
    if k=='UnaryOperator':
        c=E(I[0]); o=n['opcode']
        if o=='&': return AD(I[0])
        if o=='*':
            m=c
            return f'(*{c})' if re.match(r'^\w+$',c) else f'(*({c}))' if not c.startswith('&') else c[1:]
        if o=='-' and c.startswith('-'): c=f'({c})'
        if o=='-' and not re.match(r'^[\w.\->()\[\]]+$',c) and ' ' in c and not c.endswith(')'): c=f'({c})'
        return c+o if n.get('isPostfix') else o+c
    if k=='ConditionalOperator': return f'{E(I[0])} ? {E(I[1])} : {E(I[2])}'
    if k=='ArraySubscriptExpr': return f'{E(I[0])}[{E(I[1])}]'
    if k=='UnaryExprOrTypeTraitExpr':
        t=n.get('argType'); return f"(int32)sizeof({T(t['qualType'])})" if t else f'(int32)sizeof({E(I[0])})'
    if k=='CallExpr':
        c=I[0]
        while c['kind'] in('ImplicitCastExpr','ParenExpr'): c=inner(c)[0]
        if c['kind']=='DeclRefExpr' and c['referencedDecl']['name']=='loveAssert':
            return f'b2Assert({E(I[1])})'
        if c['kind']=='DeclRefExpr' and c['referencedDecl']['id'] in canon: return CALL(canon[c['referencedDecl']['id']],None,I[1:])
        if c['kind']=='MemberExpr' and c.get('referencedMemberDecl') in canon: return CALL(canon[c['referencedMemberDecl']],None,I[1:])
        return f"{E(I[0])}({', '.join(E(a) for a in I[1:])})"
    if k=='CXXMemberCallExpr':
        c=I[0]
        while c['kind'] in('ParenExpr','ImplicitCastExpr'): c=inner(c)[0]
        i=c['referencedMemberDecl']
        b=inner(c)[0]
        sp=E(b) if c.get('isArrow') else AD(b)
        if c['name'].startswith('~'):
            m=canon.get(i); return CALL(m,sp,[])
        q=c.get('hasQualifier') or 'nonOdrUseReason' in c and False
        return CALL(canon[i],sp,I[1:],direct=bool(q))
    if k=='CXXOperatorCallExpr':
        c=I[0]
        while c['kind']=='ImplicitCastExpr': c=inner(c)[0]
        m=canon.get(c['referencedDecl']['id']); d=funcs[m]['decl'] if m else None
        if d is None or c['referencedDecl']['name']=='operator=': return f'{E(I[1])} = {E(I[2])}'
        if funcs[m]['cls']: return CALL(m,AD(I[1]),I[2:])
        return CALL(m,None,I[1:])
    if k in('CXXConstructExpr','CXXTemporaryObjectExpr'):
        t=cn(re.sub('^const ','',pty(n))); ct=n.get('ctorType',{}).get('qualType') 
        if ct is None:
            sg='void ('+', '.join(pty(a) for a in I)+')'
            ct=sg
            cand=[funcs[m] for m in order if funcs[m]['cls']==t and funcs[m]['k']=='CXXConstructorDecl' and len(funcs[m]['params'])==len(I)]
            if len(I)==1 and cn(re.sub('^const ','',pty(I[0])))==t: return E(I[0])
            ct=cand[0]['decl']['type']['qualType'] if cand else ct
        if re.search(r'\((const )?(\w+::)?'+re.escape(t.split('_')[-1])+r' &+\)',ct): return E(I[0])
        m=ctor_find(t,ct,len(I))
        if not I and ctor_empty(m): return f'({t}){{0}}'
        makers.add((t,m)); use(m); mdep.add((t,m))
        return f"{funcs[m]['n'].replace('ctor','make')}({', '.join(ARGS(m,I))})"
    if k=='CXXNewExpr':
        t=T(pty(n)); cls=t.replace('*','').strip()
        ce=[x for x in I if x['kind']=='CXXConstructExpr'][0]; pl=[x for x in I if x is not ce]
        m=ctor_find(cls,ce['ctorType']['qualType'],0)
        p=E(pl[-1]) if pl else 0
        if re.match(r'^\(.*\*\)',p) is None: p=f'({t}){p}' if re.match(r'^\w+$',p) else f'({t})({p})'
        return f"{use(m)}({', '.join([p]+ARGS(m,inner(ce)))})"
    if k=='InitListExpr': return '{'+', '.join(E(x) for x in I)+'}'
    if k=='CXXDefaultArgExpr': raise Exception('defarg')
    if k=='ImplicitValueInitExpr': return '0'
    raise Exception(k+' '+str(n)[:300])
mdep=set(); makers=set(); sdep=set()
def VD(v,ind):
    q=pty(v); nm=v['name']; I=[x for x in inner(v) if x.get('kind') and 'Comment' not in x['kind']]
    st='static ' if v.get('storageClass')=='static' else ''
    e=I[0] if I and 'init' in v else None
    if q.strip().endswith('&'):
        base=q.strip()[:-1].strip()
        x=e
        if refval(x): localref[v['id']]=False; return [f"{T(re.sub('^const ','',base),nm)} = {E(e)};"]
        localref[v['id']]=True
        return [f"{T(base+' *',nm)} = {AD(e)};"]
    localref[v['id']]=False
    q0=re.sub(r'^const ','',q)
    if e is None: return [f'{st}{T(q,nm)};']
    x=e
    while x['kind']=='ExprWithCleanups': x=inner(x)[0]
    if x['kind']=='CXXConstructExpr' and not inner(x):
        t=cn(q0)
        if '[' in t: return [f'{T(q0,nm)};']
        m=ctor_find(t,x['ctorType']['qualType'],0)
        r=[f'{T(q0,nm)};']
        if not ctor_empty(m): r.append(f'{use(m)}(&{nm});')
        if t=='b2GrowableStack': r=[f'{T(q0,nm)};',f'{use(m)}(&{nm});']
        return r
    if x['kind']=='CXXConstructExpr' and cn(q0) not in VAL:
        t=cn(q0); ct=x['ctorType']['qualType']; m=ctor_find(t,ct,0)
        if m and not re.search(r'\((const )?'+t+' &',ct): return [f'{T(q0,nm)};',f"{use(m)}({', '.join(['&'+nm]+ARGS(m,inner(x)))});"]
    return [f'{st}{T(q if st else q0 if cn(q0) in VAL or 1 else q,nm)} = {E(e)};']
dtors=[]
def B(n,ind):
    if n['kind']=='CompoundStmt': return '{\n'+''.join(ST(x,ind+1) for x in inner(n))+'    '*ind+'}'
    return '{\n'+ST(n,ind+1)+'    '*ind+'}'
def ST(n,ind):
    p='    '*ind; k=n.get('kind'); I=inner(n)
    if not k: return ''
    if k=='CompoundStmt': return p+B(n,ind)+'\n'
    if k=='DeclStmt': return ''.join(p+l+'\n' for v in I if v['kind']=='VarDecl' for l in VD(v,ind))
    if k=='IfStmt':
        s=p+f'if ({E(I[0])}) '+B(I[1],ind)
        if len(I)>2:
            e=I[2]
            s+=' else '+(ST(e,ind).lstrip() if e['kind']=='IfStmt' else B(e,ind)+'\n')
        else: s+='\n'
        return s
    if k=='ForStmt':
        a,_,c,i,b=I
        ini=''
        pre=''
        if a.get('kind')=='DeclStmt':
            vs=[v for v in inner(a)]
            ds=[VD(v,0)[0] for v in vs]
            if len(ds)==1: ini=ds[0][:-1]
            else:
                q=T(pty(vs[0])); base=q.replace('*','').strip()
                ini=ds[0][:-1]+''.join(', '+('*' if '*' in T(pty(v)) else '')+re.sub(r'^.*?\b'+v['name']+r'\b',v['name'],d[:-1],1) for v,d in zip(vs[1:],ds[1:]))
        elif a.get('kind'): ini=E(a)
        return p+f"for ({ini}; {E(c) if c.get('kind') else ''}; {E(i) if i.get('kind') else ''}) {B(b,ind)}\n"
    if k=='WhileStmt': return p+f'while ({E(I[0])}) {B(I[1],ind)}\n'
    if k=='DoStmt': return p+f'do {B(I[0],ind)} while ({E(I[1])});\n'
    if k=='SwitchStmt': return p+f'switch ({E(I[0])}) {B(I[1],ind)}\n'
    if k=='CaseStmt': return p+f'case {E(I[0])}:\n'+ST(I[-1],ind+1)
    if k=='DefaultStmt': return p+'default:\n'+ST(I[0],ind+1)
    if k=='BreakStmt': return p+'break;\n'
    if k=='ContinueStmt': return p+'continue;\n'
    if k=='NullStmt': return p+';\n'
    if k=='ReturnStmt':
        if not I: return p+'return;\n'
        return p+f'return {AD(I[0]) if retptr else E(I[0])};\n'
    c=E(n)
    while c.startswith('(*') and c.endswith(')') and bal(c[2:-1]): c=c[2:-1]
    return p+c+';\n'
retptr=False
def proto(m):
    f=funcs[m]; d=f['decl']; cls=f['cls']; ps=[]
    dn='dtor' if d['kind']=='CXXDestructorDecl' else d['name']
    v=isvirt(cls,dn) and d['kind']!='CXXConstructorDecl'
    if cls and d.get('storageClass')!='static':
        cst='const ' if re.search(r'\) const',d['type']['qualType']) else ''
        ps.append(f'{rootof(cls)} *self0' if v and cls!=rootof(cls) else f'{cst if 0 else ""}{cls} *self')
    for i,q in enumerate(f['dp']): ps.append(T(pty(q),q.get('name') or f'p{i}'))
    r='void' if d['kind']=='CXXDestructorDecl' else cls+' *' if d['kind']=='CXXConstructorDecl' else T(re.sub(r'\s*\(.*','',d['type']['qualType']))
    return f"static {r}{'' if r.endswith('*') else ' '}{f['n']}({', '.join(ps) or 'void'})"
def body(m):
    global fdep,retptr
    f=funcs[m]; d=f['d']; cls=f['cls']; decl=f['decl']
    fdep=set(); localref.clear(); mdep.clear()
    for q in f['dp']+f['params']: localref[q['id']]=isptr_param(pty(q))
    dn='dtor' if d['kind']=='CXXDestructorDecl' else d['name']
    cs=[c for c in inner(d) if c.get('kind')=='CompoundStmt']
    out=''
    retptr=d['kind'] in('FunctionDecl','CXXMethodDecl') and isptr_param(re.sub(r'\s*\(.*','',decl['type']['qualType']))
    if d['kind']!='CXXConstructorDecl' and isvirt(cls,dn) and cls!=rootof(cls): out+=f'    {cls} *self = ({cls} *)self0;\n'
    if d['kind']=='CXXConstructorDecl':
        ini=[c for c in inner(d) if c.get('kind')=='CXXCtorInitializer']
        for c in ini:
            if 'baseInit' in c:
                s=ctor_init(c,'self'); out+=f'    {s}\n' if s else ''
        if virt.get(rootof(cls)): out+=(f'    self->vt = &{cls}_vt;\n' if cls==rootof(cls) else f'    (({rootof(cls)} *)self)->vt = &{cls}_vt;\n'); vtneed.add(cls)
        for c in ini:
            if 'baseInit' not in c:
                s=ctor_init(c,'self'); out+=f'    {s}\n' if s else ''
        if not cs:
            for c in inner(recs[cls]):
                if c.get('kind')=='FieldDecl' and cn(pty(c)) in recs and not ini:
                    mm=ctor_find(cn(pty(c)),'void ()',0)
                    if not ctor_empty(mm): out+=f"    {use(mm)}(&self->{c['name']});\n"
    if cs: out+=''.join(ST(x,1) for x in inner(cs[0]))
    if d['kind']=='CXXConstructorDecl': out+='    return self;\n'
    if d['kind']=='CXXDestructorDecl':
        for c in reversed(inner(recs[cls])):
            if c.get('kind')=='FieldDecl' and cn(pty(c)) in recs:
                mm=[x for x in order if funcs[x]['cls']==cn(pty(c)) and funcs[x]['k']=='CXXDestructorDecl' and any(z.get('kind')=='CompoundStmt' for z in inner(funcs[x]['d']))]
                if mm: out+=f"    {use(mm[0])}(&self->{c['name']});\n"
    # destructors of locals whose class has work to do in it (all of them live until the end of the function), last one first
    for t,l in reversed(re.findall(r'^    (b2GrowableStack|b2Island|b2ContactSolver) (\w+);',out,re.M)):
        mm=[x for x in order if funcs[x]['cls']==t and funcs[x]['k']=='CXXDestructorDecl' and any(z.get('kind')=='CompoundStmt' for z in inner(funcs[x]['d']))][0]
        out=re.sub(r'^( *)return(.*);$',lambda q:f'{q[1]}{{ {use(mm)}(&{l}); return{q[2]}; }}',out,flags=re.M)
        out+=f'    {use(mm)}(&{l});\n'
    f['mk']=set(mdep)
    return out
vtneed=set()
for m in order:
    f=funcs[m]; f['dp']=[p for p in inner(f['d']) if p.get('kind')=='ParmVarDecl']
    f['params_def']=f['params'] if any(inner(p) for p in f['params']) else f['dp']
# reachability from the names the wrapper uses
words=sorted(set(re.findall(r'\bb2\w+',rootsrc))); byname={funcs[m]['n']:m for m in order}
todo=[byname[w] for w in words if w in byname]+[m for m in order if funcs[m]['n'].replace('ctor','make') in words]
for m in order:
    if funcs[m]['n'].replace('ctor','make') in words and 'ctor' in funcs[m]['n']: makers.add((funcs[m]['cls'],m))
for w in words:
    if w.endswith('_vt') and w[:-3] in recs: vtneed.add(w[:-3])
done={}; vtdone=set()
def hasbody(m): return funcs[m]['k']=='CXXDestructorDecl' or any(c.get('kind')=='CompoundStmt' for c in inner(funcs[m]['d'])) or funcs[m]['k']=='CXXConstructorDecl'
def vimpl(cls,nm):
    c=cls
    while c:
        for m in order:
            f=funcs[m]
            if f['cls']==c and ('dtor' if f['k']=='CXXDestructorDecl' else f['decl']['name'])==nm and f['k']!='CXXConstructorDecl' and (hasbody(m)): return m
        c=bases(c)[0] if bases(c) else None
while todo:
    m=todo.pop()
    if m in done: continue
    if not hasbody(m): print('// no body',funcs[m]['n'],file=sys.stderr); done[m]=None; continue
    done[m]=body(m); todo+=sorted(fdep)
    for c in sorted(vtneed-vtdone):
        vtdone.add(c); 
        for nm in virt[rootof(c)]:
            i=vimpl(c,nm)
            if i: todo.append(i)
    if not todo:
        pass
out=[]
P=out.append
# types
need=set()
P('/* Box2D 2.3.2 as C. Generated from the C++ source that LÖVE 11.5 ships (src/libraries/Box2D) with tools/cxx2c.py; do not edit by hand.\n *\n'
' * Copyright (c) 2006-2013 Erin Catto http://www.box2d.org\n *\n * This software is provided \'as-is\', without any express or implied warranty. In no event will the authors be held liable for any damages\n'
' * arising from the use of this software. Permission is granted to anyone to use this software for any purpose, including commercial\n * applications, and to alter it and redistribute it freely, subject to the following restrictions:\n'
' * 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this\n *    software in a product, an acknowledgment in the product documentation would be appreciated but is not required.\n'
' * 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.\n * 3. This notice may not be removed or altered from any source distribution.\n * This is an altered version: it was translated to C. */\n')
cl=[c for c in recorder if not re.search('Draw|Rope$|Version',c)]
text='\n'.join(x or '' for x in done.values())+rootsrc
for c in cl: P(f'typedef struct {c} {c};')
P('typedef struct b2Draw b2Draw;')
for t,n in typedefs.items():
    if t.startswith('b2'): P(f"typedef {T(n['type'].get('desugaredQualType') or n['type']['qualType'],t)};")
ets=[]
def enums(n):
    if n.get('kind')=='EnumDecl':
        v=0; l=[]
        for c in inner(n):
            if c['kind']!='EnumConstantDecl': continue
            e=[x for x in inner(c) if 'Comment' not in x['kind']]
            if e: l.append(f"{enumc[c['id']]} = {E(e[0])}")
            else: l.append(enumc[c['id']])
        P(f"enum {{ {', '.join(l)} }};")
    for c in inner(n):
        if n['kind'] in('CXXRecordDecl','ClassTemplateSpecializationDecl') : enums(c)
fdep=set()
for n in top: 
    if n['kind'] in('CXXRecordDecl','EnumDecl') : enums(n)
def vtsig(rt):
    r=[]
    for nm,d in virt[rt].items():
        ps=[p for p in inner(d) if p.get('kind')=='ParmVarDecl']
        ret='void' if nm=='dtor' else T(re.sub(r'\s*\(.*','',d['type']['qualType']))
        r.append(f"    {ret}{'' if ret.endswith('*') else ' '}(*{nm})({', '.join([rt+' *self']+[T(pty(p),p.get('name') or f'p{i}') for i,p in enumerate(ps)])});")
    return '\n'.join(r)
emitted=set()
def fields(r):
    s=[];I=inner(r);i=0
    while i<len(I):
        c=I[i]
        if c.get('kind')=='CXXRecordDecl' and not c.get('name'): s.append(f"    {c['tagUsed']} {{\n    "+'\n    '.join(fields(c))+'\n    };')
        elif c.get('kind')=='FieldDecl' and c.get('name'): s.append(f"    {T(pty(c),c['name'])};")
        i+=1
    return s
def rec(c):
    if c in emitted or c not in recs or c not in cl: return
    emitted.add(c)
    for b in bases(c): rec(b)
    def dep(r):
        for f in inner(r):
            if f.get('kind')=='FieldDecl' and '*' not in pty(f) and '&' not in pty(f): rec(cn(re.sub(r'\s*\[.*|const ','',pty(f))))
            if f.get('kind')=='CXXRecordDecl' and not f.get('name'): dep(f)
    dep(recs[c])
    v=virt.get(c)
    if v: P(f'typedef struct {{\n{vtsig(c)}\n}} {c}_VT;')
    P(f"struct {c} {{")
    if v and not bases(c): P(f'    const {c}_VT *vt;')
    for b in bases(c): P(f'    {b} base;')
    fs=fields(recs[c])
    for x in fs: P(x)
    if not fs and not v and not bases(c): P('    char unused;')
    P('};')
for c in cl: rec(c)
P('''
#define b2_maxManifoldPoints 2
#define b2_maxPolygonVertices 8
static bool g_blockSolve = true;
static float b2Timer_GetMilliseconds(b2Timer *self) { (void)self; return 0.0f; }   /* the profile of a step is not measured */
static void b2Timer_Reset(b2Timer *self) { (void)self; }
#define b2Alloc malloc
#define b2Free free
#define b2Log(...) ((void)0)
''')
bodies=[(m,done[m]) for m in order if done.get(m) is not None]
for m,_ in bodies: P(proto(m)+';')
mk=[(t,m) for t,m in sorted(makers) if done.get(m) is not None]
def mkproto(t,m):
    f=funcs[m]; return f"static inline {t} {f['n'].replace('ctor','make')}({', '.join(T(pty(q),q.get('name')) for q in f['dp']) or 'void'})"
P('')
for c in sorted(vtdone):
    rt=rootof(c); l=[]
    for nm in virt[rt]:
        i=vimpl(c,nm)
        if i and done.get(i) is not None: l.append(f".{nm} = {funcs[i]['n']}")
    P(f"static const {rt}_VT {c}_vt = {{{', '.join(l) or 'NULL'}}};")
P('')
for s in sorted(set(sdep)|{w for w in words if w in statics}):
    v=statics[s]; e=[x for x in inner(v) if 'Comment' not in x['kind']] if 'init' in v else None
    fdep=set()
    a=T(pty(v),s)
    if e and e[0]['kind']=='CXXConstructExpr': e=None
    P(f"static {a.replace('const ','') if not e else a}{' = '+E(e[0]) if e else ''};")
P('')
for t,m in mk:
    f=funcs[m]; P(f"{mkproto(t,m)} {{ {t} r; {f['n']}({', '.join(['&r']+[(q.get('name')) for q in f['dp']])}); return r; }}")
P('')
for m,b in bodies: P(f'{proto(m)} {{\n{b}}}')
txt='\n'.join(out)
txt=txt.replace('static void b2ContactManager_Destroy(b2ContactManager *self, b2Contact *c) {','static void b2ContactManager_Destroy(b2ContactManager *self, b2Contact *c) {\n    B2_CONTACT_GONE(self, c);')
txt=re.sub(r'sort\((self->m_pairBuffer), \1 \+ self->m_pairCount, b2PairLessThan\)',r'qsort(\1, (size_t)self->m_pairCount, sizeof(b2Pair), b2PairOrder)',txt)
txt=txt.replace("static bool g_blockSolve = true;","static bool g_blockSolve = true;\nstatic int b2PairOrder(const void *a, const void *b) {   /* by the first, then the second proxy */\n    const b2Pair *p = a, *q = b;\n    if (p->proxyIdA != q->proxyIdA) return p->proxyIdA < q->proxyIdA ? -1 : 1;\n    return p->proxyIdB < q->proxyIdB ? -1 : p->proxyIdB > q->proxyIdB;\n}")
txt=txt.replace('    int32 ix = (*((int32 *)(&x)));\n    return (ix & 2139095040) != 2139095040;','    return isfinite(x);')
txt=txt.replace('struct b2ContactID {','union b2ContactID {').replace('typedef struct b2ContactID ','typedef union b2ContactID ')
print(txt)
