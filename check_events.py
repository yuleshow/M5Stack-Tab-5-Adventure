#!/usr/bin/env python3
import sys, re
from datetime import datetime

text = sys.stdin.read()
events = re.findall(r'BEGIN:VEVENT(.*?)END:VEVENT', text, re.DOTALL)

target_start = datetime(2026, 3, 9)
target_end = datetime(2026, 3, 15)

for evt in events:
    summary_m = re.search(r'SUMMARY:(.*)', evt)
    dtstart_m = re.search(r'DTSTART[^:]*:(.*)', evt)
    rrule_m = re.search(r'RRULE:(.*)', evt)
    if not summary_m or not dtstart_m:
        continue
    summary = summary_m.group(1).strip()
    dtstart = dtstart_m.group(1).strip()
    rrule = rrule_m.group(1).strip() if rrule_m else ''
    datepart = dtstart[:8]
    try:
        dt = datetime.strptime(datepart, '%Y%m%d')
    except:
        continue
    show = False
    if target_start <= dt <= target_end:
        show = True
    if 'FREQ=YEARLY' in rrule:
        try:
            yearly = dt.replace(year=2026)
            if target_start <= yearly <= target_end:
                until_m = re.search(r'UNTIL=(\d{8})', rrule)
                if until_m:
                    until_dt = datetime.strptime(until_m.group(1), '%Y%m%d')
                    if yearly > until_dt:
                        continue
                show = True
        except:
            pass
    if 'FREQ=MONTHLY' in rrule:
        bymonthday_m = re.search(r'BYMONTHDAY=(\d+)', rrule)
        if bymonthday_m:
            md = int(bymonthday_m.group(1))
            if 9 <= md <= 15:
                until_m = re.search(r'UNTIL=(\d{8})', rrule)
                expired = False
                if until_m:
                    until_dt = datetime.strptime(until_m.group(1), '%Y%m%d')
                    if datetime(2026, 3, md) > until_dt:
                        expired = True
                if not expired:
                    show = True
    if show:
        print(f'{dtstart:20s} | {rrule:50s} | {summary}')
