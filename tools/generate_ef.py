"""Offline signal selection and conversion checks for BMW E/F candidate profiles."""
import hashlib
import json
import math
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from series_ef import BASE, ROOT, Bench, catalog, prg
from prepare_reference import REVISION
from kwp_catalog import SIGNALS
from diag_catalog import LABELS
sys.path.insert(0,str(ROOT.parent/'cic-bmw-diagnostics/tools'))
from prg import tables

NAMES=[
 'MOTORDREHZAHL NMOT NMOT_W_MW','KUEHLMITTELTEMPERATUR TCO_MES TMOT',
 'OELTEMPERATUR MOTOROEL_TEMPERATUR','LADEDRUCK_IST LADEDRUCK ABSOLUTDRUCK_SAUGROHR',
 'UMGEBUNGSDRUCK ATMOSPHAERENDRUCK','MOTORMOMENT_AKTUELL TQI_AV MKIST',
 'LADEDRUCK_SOLL','RAILDRUCK_IST RAILDRUCK','RAILDRUCK_SOLL',
 'ANSAUGLUFTTEMPERATUR AN_LUFTTEMPERATUR TIA TANS',
 'LMM_MASSE MAF_KGH_MES_BAS_1 MAF_KGH_MES_BAS MSHFM','EINSPRITZMENGE_AKTUELL',
 'ABGASTEMPERATUR_KAT ABGASTEMPERATUR_VOR_OXIDATIONSKATALYSATOR',
 'ABGASTEMPERATUR_CSF ABGASTEMPERATUR_VOR_PARTIKELFILTER',
 'DIFFERENZDRUCK_CSF DIFFERENZDRUCK_UEBER_PARTIKELFILTER',
 'RUSSMASSE_IM_PARTIKELFILTER','OELASCHENMASSE','REGENERATION_LAEUFT',
 'REGENERATION_FAHRSTRECKE FAHRSTRECKE_SEIT_LETZTER_REGENERATION',
 'PEDALWERT FAHRPEDALWERT WPED']+['']*6+[
 # Petrol (26..31): ignition, lambda per bank, throttle, wastegate, low-pressure fuel.
 'ZUENDWINKEL_ZYL1 ZUENDZEITPUNKT_ZYL1 ZUENDWINKEL ZUENDWINKEL_IST',
 'LAMBDA_BANK1 LAMBDA_ISTWERT_GRUPPE1 LAMBDA_ISTWERT_BANK1 LAMBDA_IST_BANK1',
 'LAMBDA_BANK2 LAMBDA_ISTWERT_GRUPPE2 LAMBDA_ISTWERT_BANK2 LAMBDA_IST_BANK2',
 'DROSSELKLAPPENWINKEL AKTUELLER_DK_WINKEL DROSSELKLAPPE_IST',
 'WASTEGATE_1_PWM WASTEGATE_PWM WASTEGATE_1_TASTVERHAELTNIS',
 'KRAFTSTOFF_NIEDERDRUCK KRAFTSTOFFDRUCK_NIEDERDRUCK NIEDERDRUCK']
PETROL=range(26,32)
BATTERY=36
# The voltage the ECU works with; some petrol DMEs only have the one of its own converter.
BATTERY_RESULTS=('STAT_UBATT_WERT','STAT_UBATT_AD_WANDLER_WERT')
# Diesel: lambda measured by the sensor before the particulate filter (issue 50), shown as bank 1.
LAMBDA=27
DIESEL_LAMBDA=('STAT_LAMBDA0_WERT','STAT_LAMBDA_WERT')
RESULTS={'STAT_'+key+'_WERT':i for i,n in enumerate(NAMES) for key in n.split()}
RESULTS.update({r:s for s,j,r,_ in SIGNALS})
RESULTS.update({'STAT_UBATT_WERT':BATTERY,'STAT_UB_WERT':BATTERY}) # the second one, in STATUS_MESSWERTE of the older petrol DMEs
LABEL_MAP={l.upper():i for i,l in enumerate(LABELS) if i!=17}
LABEL_MAP.update({'FBC_QDVTCYLPHYS_01_'+str(i):20+i for i in range(6)})
# EDC16 (DDE6, M57N2): smooth-running (FBC) quantity correction per physical cylinder.
LABEL_MAP.update({'INJVLV_QFBCCYL[%d]'%i:20+i for i in range(6)})
# CSV export only (34, 35): filtered and uncorrected DPF pressure drop, to compare with ISTA.
EXPORT_ONLY={'EXH_PFLTPPFLTDIFF':34,'EXH_PPFLTDIFF':35}
LABEL_MAP.update(EXPORT_ONLY)
# Per ECU: results of a job that is read anyway. Ignition and throttle of the N62 TU (issue 11).
# Its oil temperature is only in STATUS_MESSWERTE_OEL, which needs service 30: not read.
# The N52 of the F series has no turbo: 4205 (before the throttle) stays blank, 4202 is its manifold sensor (issue 21).
# On the N54 of the F series 4205 gave wrong values in a car, below the atmosphere and out of range on throttle (issue 40).
EXTRA={'N62_TUE2':{'STAT_ZWOUT_WERT':26,'STAT_WDKBA_WERT':29},'MSV90':{'STAT_SAUGROHRDRUCK_WERT':3},
       'MSD87':{'STAT_SAUGROHRDRUCK_WERT':3}}
WIDTH={'char':1,'int':2,'integer':2,'long':4,'byte':1,'word':2}
OUT=BASE/'profiles'
def factor(sig,unit):
    u=unit.lower().replace(' ','').replace('°','')
    if sig==0 and u in ('rpm','1/min','min-1','u/min'):return 1
    if sig in (1,2,9,12,13) and u in ('degc','c','gradc'):return 1
    if sig in (3,4,6,14,34,35):return {'hpa':1,'mbar':1,'bar':1000,'kpa':10}.get(u)
    if sig==5 and u=='nm':return 1
    if sig in (7,8):return {'bar':1,'hpa':.001,'mpa':10,'kpa':.01}.get(u)
    if sig==10:return {'kg/h':1/3.6,'g/s':1}.get(u)
    if (sig==11 or sig>=20) and u in ('mg/hub','mg/cyc','mg/stk','mg/str','mg/stroke','mg'):return 1
    if sig in (15,16) and u=='g':return 1
    if sig==18:return {'m':.001,'km':1}.get(u)
    if sig==19 and u in ('%','%ped'):return 1
    if sig==26 and u in ('crk','kw','grdkw','gradkw','grad','deg','kwvot'):return 1
    if sig in (27,28) and u in ('-','','lambda'):return 1
    if sig==29 and u in ('%','%dk','tps','grad','deg'):return 1
    if sig==30 and u=='%':return 1
    if sig==BATTERY:return {'v':1,'volt':1,'mv':.001}.get(u)
    if sig==31:return {'hpa':.001,'mbar':.001,'bar':1,'kpa':.01}.get(u)

def read_spec(d,target,uds):
    seq=[x for x in d.get('exchanges',[]) if x['request'] not in ('1A80','22F150')]
    if not seq or any(x['target']!=target for x in seq):return
    q=[x['request'] for x in seq]
    if len(q)==1 and (re.fullmatch('22....',q[0]) and q[0]!='22F303' or
                        not uds and re.fullmatch('2C10(....)+',q[0])):
        return tuple(q)
    if len(q)==3:
        if uds and q[0]=='2C03F303' and re.fullmatch('2C01F303(....010[1-4])+',q[1]) and q[2]=='22F303':return tuple(q)
        if not uds and q[0]=='2CF004' and re.fullmatch('2CF002010[124]....01',q[1]) and q[2]=='21F0':return tuple(q)

def prefix(q):
    if q.startswith('22'):return '62'+q[2:]
    if q=='21F0':return '61F0'
    return '6C10'

# Choose physically plausible test inputs in the monitor's display units.
TYPICAL=[1800,85,90,1200,1000,150,1300,400,450,35,25,20,350,300,30,12,10,1,70,25]+[0.5]*6+[12,1.0,1.0,20,40,5]+[0,0,30,30,14]  # 32,33 derived; 34,35 export-only DPF

def fit(call,key,n,sig,factor):
    def get(data):
        x=call(bytes(data)).get(key)
        if not isinstance(x,(int,float)) or not math.isfinite(x):raise ValueError()
        return x
    zero=get(bytes(n))
    changes={}
    for i in range(n):
        v=bytearray(n)
        for marker in (16,1,2):
            v[i]=marker
            try:
                diff=(get(v)-zero)/marker
                break
            except ValueError:continue
        else:raise ValueError()
        if diff:changes[i]=diff
    if not changes:raise ValueError()
    pos=min(changes);w=len(changes)
    if w not in (1,2,4) or max(changes)!=pos+w-1:raise ValueError()
    little=abs(changes[pos])<abs(changes[pos+w-1])
    order='little' if little else 'big'
    def at(raw):
        b=bytearray(n);b[pos:pos+w]=raw.to_bytes(w,order)
        return get(b)
    high=1<<(8*w-1)
    signed=at(high)<at(high-1)
    scale=(at(high//2)-at(high//4))/(high//4)
    if not scale:raise ValueError()
    add=at(high//4)-scale*(high//4)
    samples=[]
    # Some DME jobs reject RPM above the engine range.
    probes=[0,1,high//3,high-1,high,high+high//3,2*high-1]
    if key=='STAT_NMOT_W_MW_WERT' and w==2 and scale==0.25 and not signed:
        probes=[0,1,3200,12000,24000,32767,32768]
    typical=round((TYPICAL[sig]/factor-add)/scale)
    if (-high if signed else 0)<=typical<(high if signed else high*2):
        probes.append(typical%(high*2))
    for raw in probes:
        x=at(raw)
        if not math.isclose(x,(raw-2*high if signed and raw>=high else raw)*scale+add,rel_tol=1e-5,abs_tol=1e-4):raise ValueError()
        samples.append([raw,x])
    return pos,w,int(little),int(signed),scale,add,samples

def generate(item):
    ecu,rows=item
    path=prg(ecu)
    if not path:
        return dict(ecu=ecu,state='missing PRG',identifiers=rows)
    target=int(rows[0]['address'],16);uds=rows[0]['protocol']=='UDS'
    assert all(int(r['address'],16)==target and (r['protocol']=='UDS')==uds for r in rows)
    diesel=all('diesel' in r['name'].lower() for r in rows)
    b=Bench(path)
    signals={};jobs={}
    # A single SGBD can serve both four- and six-cylinder applications.
    four=any('4 Zylinder' in r['name'] or 'N47' in r['name'] for r in rows)
    def probe(job,arg,n,desired=None):
        cache={}
        def data(payload):
            if payload not in cache:
                d=b.run(job,arg,payload)
                rec={k.upper():v for r in d.get('results',[]) for k,v in r.items()}
                cache[payload]=(read_spec(d,target,uds),rec)
            return cache[payload]
        seq,rec=data(bytes(n))
        if not seq or rec.get('JOB_STATUS')!='OKAY':return
        def call(payload):
            code,values=data(payload)
            if seq!=code or values.get('JOB_STATUS')!='OKAY':raise ValueError()
            return values
        for key in rec:
            if not key.endswith('_WERT'):continue
            sig=RESULTS.get(key,EXTRA.get(ecu,{}).get(key))
            if desired and desired[0]==key:sig=desired[1]
            if sig is None or sig in signals or (not diesel and (12<=sig<=18 or sig in (34,35))) or (diesel and sig in PETROL and not (desired and desired[0]==key)):continue
            if four and sig in (24,25):continue
            if sig==17:
                try:
                    def bit_value(i):
                        buf=bytearray(n)
                        buf[i//8]=1<<(i%8)
                        return call(bytes(buf))[key]
                    bits=[i for i in range(8*n) if bit_value(i)]
                    if len(bits)!=1 or rec[key]!=0 or bit_value(bits[0])!=1:continue
                    byte,bit=divmod(bits[0],8)
                    mask=1<<bit
                    for example in [0,mask,255-mask,255]:
                        buf=bytearray(n);buf[byte]=example
                        if call(bytes(buf))[key]!=int(bool(example&mask)):raise ValueError()
                except ValueError:continue
                idx=jobs.setdefault(seq,(len(jobs),job))[0]
                offset=byte+len(prefix(seq[-1]))//2
                signals[sig]=dict(job=idx,key=key,unit='boolean',argument=arg,samples=[0,1],
                                  line=f'bit 17 {idx} {offset} 1 {mask:02x}')
                continue
            unit=rec.get(key[:-4]+'EINH','')
            f=factor(sig,unit)
            if f is None:continue
            try:pos,w,little,signed,m,a,samples=fit(call,key,n,sig,f)
            except ValueError:continue
            idx=jobs.setdefault(seq,(len(jobs),job))[0]
            offset=pos+len(prefix(seq[-1]))//2
            signals[sig]=dict(job=idx,key=key,unit=unit,argument=arg,samples=samples,factor=f,
                line=f'value {sig} {idx} {offset} {w} {little} {signed} {m*f:.15g} {a*f:.15g}')
    try:
        available={r.get('JOBNAME') for r in b.run('_JOBS')['results']}
        if 'STATUS_MESSWERTE' in available:probe('STATUS_MESSWERTE','',32)
        rows_of=[r for name,tab in tables(path,{'SG_FUNKTIONEN' if uds else 'MESSWERTETAB'}) for r in tab]
        # Diesel: 'Toel' is the oil temperature the DDE sends on the bus, so the one the instrument cluster shows.
        # The other oil values are the level sensor's or a sensor many engines do not have (issues 28 and 33).
        bus_oil=next((r for r in rows_of if diesel and r.get('RESULTNAME','').upper()=='STAT_TOEL_WERT'),None)
        def table_read(r,sig):
            label=r.get('LABEL','')
            width=WIDTH.get(r.get('DATENTYP','-').split()[-1].lower())
            if not width:return
            job='STATUS_LESEN' if uds else 'STATUS_MESSWERTBLOCK_LESEN'
            arg='LABEL;'+label if uds else 'JA;'+r['ARG']
            if uds and job not in available and 'STATUS_BLOCK_LESEN' in available:
                # Bosch UDS DMEs (MSD87, MEVD17, N55/S55): dynamic block F303 by table argument.
                job,arg='STATUS_BLOCK_LESEN','3;JA;ARG;'+r['ARG']
            if job in available:probe(job,arg,width,(r.get('RESULTNAME','').upper(),sig))
        for sig,job,_,_ in SIGNALS:
            if sig==2 and bus_oil:table_read(bus_oil,2)
            if job in available and sig not in signals and (diesel or sig<12):
                probe(job,'',14 if job=='STATUS_REGENERATION_CSF' else 16)
        if 'STATUS_PEDALWERTGEBER' in available:probe('STATUS_PEDALWERTGEBER','',32)
        for r in rows_of:
            label=r.get('LABEL','')
            key=r.get('RESULTNAME','').upper()
            sig=RESULTS.get(key,EXTRA.get(ecu,{}).get(key,LABEL_MAP.get(label.upper())))
            if sig is None or sig==BATTERY or sig in signals or (not diesel and 12<=sig<=18) or (diesel and sig in PETROL):continue
            if four and sig in (24,25):continue
            table_read(r,sig)
        for name in BATTERY_RESULTS:
            for r in rows_of:
                if BATTERY not in signals and r.get('RESULTNAME','').upper()==name:table_read(r,BATTERY)
        for name in DIESEL_LAMBDA:
            for r in rows_of:
                if diesel and LAMBDA not in signals and r.get('RESULTNAME','').upper()==name:table_read(r,LAMBDA)
        if BATTERY not in signals and 'STATUS_UBATT' in available:probe('STATUS_UBATT','',32)
    finally:b.close()
    lines=['N57PROFILE '+('2' if uds else '3'),'name '+ecu,'target %02X'%target,
           'tester '+('F4' if uds else 'F7'),'verified 0','evidence offline-bench-only',
           'provenance '+hashlib.sha256(path.read_bytes()).hexdigest(),'reference '+REVISION]
    for seq,(idx,job) in jobs.items():
        lines.append(f'job {idx} {job} {seq[-1]} {prefix(seq[-1])}')
        for step in seq[:-1]:lines.append(f'step {idx} {step} 6C{step[2:8]}')
        lines.extend(v['line'] for v in signals.values() if v['job']==idx)
    if signals:(OUT/(ecu+'.profile')).write_text('\n'.join(lines)+'\n',encoding='ascii')
    print(ecu,len(signals),flush=True)
    return dict(ecu=ecu,state='candidate' if signals else 'no compatible signal',identifiers=rows,signals=signals)
if __name__=='__main__':
    OUT.mkdir(exist_ok=True,parents=True)
    with ThreadPoolExecutor(4) as pool:
        result=list(pool.map(generate,catalog().items()))
    (BASE/'coverage.json').write_text(json.dumps(result,indent=2),encoding='utf8')
