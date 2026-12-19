"""Export CreatureTraits sheet -> Profiles.csv + Races.csv for the DLL.
Usage: python export_csv.py CreatureTraits_Sheet_v5.xlsx OUTPUT_FOLDER
Put the two CSVs in  <mod>\\SKSE\\Plugins\\CreatureTraits\\"""
import csv, sys, os, warnings
warnings.filterwarnings('ignore')
from openpyxl import load_workbook
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
wb = load_workbook(src, data_only=True)
p = wb['Profiles']
hdr = {str(p.cell(1,c).value).strip(): c for c in range(1, p.max_column+1)}
need = ['Slash %','Pierce %','Blunt %','Fire %','Frost %','Shock %','Magic %','Poison %','Disease %',
        'Sneak bonus (0/1)','Illusion (0/1)','Silver bonus (0/100)','Sun bonus (0/100)',
        'Normal-weapon resist %','Enchanted counts as special']
names = ['slash','pierce','blunt','fire','frost','shock','magic','poison','disease','sneak','illusion','silver','sun','normal','enchSpecial']
mcol = hdr['Managed by CreatureTraits (Yes/No)']
with open(os.path.join(out,'Profiles.csv'),'w',newline='',encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['profile','managed']+names)
    n=0
    for r in range(2, p.max_row+1):
        nm = p.cell(r,1).value
        if not nm: continue
        row=[nm, p.cell(r,mcol).value or 'Yes']
        for h in need:
            v = p.cell(r,hdr[h]).value
            row.append('' if v is None else v)
        w.writerow(row); n+=1
R = wb['Races']
with open(os.path.join(out,'Races.csv'),'w',newline='',encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['raceEditorID','plugin','profile'])
    m=0
    for r in range(2, R.max_row+1):
        if R.cell(r,1).value:
            w.writerow([R.cell(r,1).value, R.cell(r,2).value, R.cell(r,3).value or '']); m+=1
print(f'Profiles.csv: {n} profiles, Races.csv: {m} races -> {out}')

# ---- weapon tables ----
WT = wb['WeaponTypes']
with open(os.path.join(out,'WeaponTypes.csv'),'w',newline='',encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['type','slash','pierce','blunt'])
    k=0
    for r in range(2, WT.max_row+1):
        if WT.cell(r,1).value and len(str(WT.cell(r,1).value))<40:
            w.writerow([WT.cell(r,1).value, WT.cell(r,2).value or 0, WT.cell(r,3).value or 0, WT.cell(r,4).value or 0]); k+=1
# Rules (runtime weapon classification: keywords / names / animation type)
RU = wb['Rules']
with open(os.path.join(out,'Rules.csv'),'w',newline='',encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['priority','kind','pattern','type'])
    q=0
    for r in range(2, RU.max_row+1):
        pr, kd, pt, ty = (RU.cell(r,c).value for c in range(1,5))
        if isinstance(pr,(int,float)) and kd and pt and ty:
            w.writerow([int(pr), kd, pt, ty]); q+=1
# Per-weapon overrides picked in the Weapons tab ("Override (pick a type)" column)
W = wb['Weapons']
wh = {str(W.cell(1,c).value).strip(): c for c in range(1, W.max_column+1)}
cp, cid, cov = wh['Plugin'], wh['FormID (local)'], wh['Override (pick a type)']
with open(os.path.join(out,'WeaponOverrides.csv'),'w',newline='',encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['plugin','localFormID','type'])
    n=0
    for r in range(2, W.max_row+1):
        if W.cell(r,cp).value and W.cell(r,cov).value:
            w.writerow([W.cell(r,cp).value, W.cell(r,cid).value, W.cell(r,cov).value]); n+=1
print(f'WeaponTypes.csv: {k} types, Rules.csv: {q} rules, WeaponOverrides.csv: {n} overrides')

# Actor-level rules (ghosts etc. whose race is humanoid)
if 'ActorRules' in wb.sheetnames:
    AR = wb['ActorRules']
    with open(os.path.join(out,'ActorRules.csv'),'w',newline='',encoding='utf-8') as f:
        w = csv.writer(f); w.writerow(['kind','pattern','profile'])
        z=0
        for r in range(2, AR.max_row+1):
            if AR.cell(r,1).value and AR.cell(r,2).value and AR.cell(r,3).value:
                w.writerow([AR.cell(r,1).value, AR.cell(r,2).value, AR.cell(r,3).value]); z+=1
    print(f'ActorRules.csv: {z} rules')
