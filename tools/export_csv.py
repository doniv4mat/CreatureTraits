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
