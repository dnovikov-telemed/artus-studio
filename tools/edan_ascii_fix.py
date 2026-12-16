# edan_ascii_fix.py - 2026-12-11: Edan chain UI/messages -> English ASCII (bug: mojibake, sources UTF-8 w/o BOM, project w/o /utf-8).
# Each pair: (old, new[, expected count]). File is written only if every pair matched exactly the expected number of times.
import sys, io

S = r'C:\rx\rfdc_src\sample' + '\\'

def fix(path, pairs, region=None):
    raw = open(path, 'rb').read()
    bom = raw.startswith(b'\xef\xbb\xbf')
    txt = raw[3:].decode('utf-8') if bom else raw.decode('utf-8')
    pre, body, post = '', txt, ''
    if region:
        a = txt.index(region[0]); b = len(txt) if region[1] is None else txt.index(region[1], a)
        pre, body, post = txt[:a], txt[a:b], txt[b:]
    errs = []
    for p in pairs:
        old, new = p[0], p[1]; n = p[2] if len(p) > 2 else 1
        c = body.count(old)
        if c != n: errs.append('%s: %r found %d, expected %d' % (path, old[:70], c, n)); continue
        body = body.replace(old, new)
    if errs:
        print('\n'.join(errs)); return False
    out = (b'\xef\xbb\xbf' if bom else b'') + (pre + body + post).encode('utf-8')
    open(path, 'wb').write(out)
    print('ok', path, len(pairs), 'pairs')
    return True

page = [
 ('L"Тракт отображения «как Edan» по Hilbert I+Q (источник RF — Hilbert I+Q). Картинка — в выводе ScInterp (F4). Gain, DR, TGC прибора на этот тракт не влияют."',
  'L"Display chain \\"as Edan\\" from Hilbert I+Q (RF source: Hilbert I+Q). The image goes to ScInterp output (F4). Device Gain, DR, TGC do not affect this chain."'),
 ('L"Edan-цепочка вкл  (F2)"', 'L"Edan chain on  (F2)"'),
 ('L"Растр Edan", WS_CHILD', 'L"Edan raster", WS_CHILD'),
 ('L"Gain, дБ", M', 'L"Gain, dB", M'),
 ('L"DR, дБ", M', 'L"DR, dB", M'),
 ('L"TGC, дБ", M', 'L"TGC, dB", M'),
 ('L"Режим TGC:"', 'L"TGC mode:"'),
 ('L"pou — как Edan (по умолчанию)"', 'L"pou - as Edan (default)"'),
 ('L"bump — для сравнения"', 'L"bump - for comparison"'),
 ('L"Калибровка (CIRS): 20 кадров"', 'L"Calibration (CIRS): 20 frames"'),
 ('L"Edan: выключено"', 'L"Edan: off"'),
 ('L"Gain, дБ (%g–%g, шаг %g, опорное %g)"', 'L"Gain, dB (%g-%g, step %g, ref %g)"'),
 ('L"DR, дБ (%g–%g, шаг %g)"', 'L"DR, dB (%g-%g, step %g)"'),
 ('L"TGC, дБ (%d ползунков, ±%g, шаг %g; 1 — у поверхности)"', 'L"TGC, dB (%d sliders, +/-%g, step %g; 1 = near surface)"'),
 ('L"Растр Edan (%g × %.4f мм)"', 'L"Edan raster (%g x %.4f mm)"'),
 ('L"Константы ini [edan] (F9 — перечитать): серый опоры %g; G опорное %g; TGC σ pou %g / bump %g интервала; растр %g × %.10g мм; "',
  'L"ini [edan] constants (F9 = reload): pivot gray %g; G ref %g; TGC sigma pou %g / bump %g of interval; raster %g x %.10g mm; "'),
 ('L"антиалиасинг %g шага выхода; добавка к огибающей %g; Gain по умолч. %g, DR по умолч. %g"',
  'L"anti-aliasing %g output steps; envelope floor %g; default Gain %g, default DR %g"'),
]

chain = [
 ('L"нужно gain_min < gain_max, gain_step > 0"', 'L"need gain_min < gain_max, gain_step > 0"'),
 ('L"нужно 0 < dr_min < dr_max, dr_step > 0"', 'L"need 0 < dr_min < dr_max, dr_step > 0"'),
 ('L"нужно tgc_count 1..16"', 'L"need tgc_count 1..16"'),
 ('L"нужно tgc_range_db > 0"', 'L"need tgc_range_db > 0"'),
 ('L"нужно tgc_sigma_frac > 0, tgc_bump_sigma_frac > 0"', 'L"need tgc_sigma_frac > 0, tgc_bump_sigma_frac > 0"'),
 ('L"нужно line_pitch_mm > 0, sample_pitch_mm > 0"', 'L"need line_pitch_mm > 0, sample_pitch_mm > 0"'),
 ('L"нужно aa_fwhm_frac 0..10"', 'L"need aa_fwhm_frac 0..10"'),
 ('L"нужно level_floor > 0"', 'L"need level_floor > 0"'),
 ('L"не открывается: "', 'L"cannot open: "'),
 ('L"z не возрастает: "', 'L"z is not increasing: "'),
 ('L"меньше 2 строк данных: "', 'L"fewer than 2 data rows: "'),
 ('L"Edan: нет кадра I/Q"', 'L"Edan: no I/Q frame"'),
 ('L"Edan: не загружены профили P_cal / T"', 'L"Edan: P_cal / T profiles not loaded"'),
 ('L"Edan: недопустимые константы ini [edan]: "', 'L"Edan: invalid ini [edan] constants: "'),
]

disp = [
 ('L"Edan: кадр I/Q короче заявленного"', 'L"Edan: I/Q frame shorter than declared"'),
 ('{ why = L"карта вывода ScInterp ещё не построена"; eok = false; }', '{ why = L"Edan: ScInterp output map not built yet"; eok = false; }'),
 ('L"Edan: карта растра %d×%d (шаг %.4f мм по глубине, %.4f мм по лучам) на вывод %d×%d: %s"',
  'L"Edan: raster map %dx%d (step %.4f mm in depth, %.4f mm across beams) onto output %dx%d: %s"'),
 ('L"Edan: карта растра не построена — "', 'L"Edan: raster map not built - "'),
 ('L"геометрия кадра I/Q сменилась во время сбора (глубина, плотность или частота)"', 'L"I/Q frame geometry changed during capture (depth, line density or frequency)"'),
 ('m_calibErr = ok ? L"" : L"профиль не рассчитан"', 'm_calibErr = ok ? L"" : L"profile not computed"'),
 ('L"нет кадров Hilbert I+Q (проверьте: источник RF — Hilbert I+Q, режим B, сканирование идёт)"',
  'L"no Hilbert I+Q frames (check: RF source is Hilbert I+Q, B mode, scanning is running)"'),
 ('L"калибровка уже идёт"', 'L"calibration already running"'),
 ('m_calibErr = L"отменено"', 'm_calibErr = L"cancelled"'),
 ('*note = L"нет геометрии"', '*note = L"no geometry"'),
 ('L"строки Usgfw2 %d: x %.2f..%.2f мм (поле %.2f мм); лучи RF %d: x %.2f..%.2f мм (поле %.2f мм, шаг %.4f мм); %s"',
  'L"Usgfw2 lines %d: x %.2f..%.2f mm (field %.2f mm); RF beams %d: x %.2f..%.2f mm (field %.2f mm, step %.4f mm); %s"'),
 ('L"привязка по мм" : L"ПОЛЯ НЕ СОВПАДАЮТ — растр растянут на поле строк Usgfw2"',
  'L"mapped in mm" : L"FIELDS DO NOT MATCH - raster stretched to Usgfw2 line field"'),
 ('L"координат строк Usgfw2 или лучей RF нет — растр растянут на поле строк по долям ширины; лучи RF %d, шаг %.4f мм"',
  'L"no Usgfw2 line or RF beam coordinates - raster stretched to line field by width fraction; RF beams %d, step %.4f mm"'),
 ('L"; глубина: шаг Usgfw2 %.4f мм, RF %.5f мм, z0 RF %.2f мм; рядов с изображением %d из %d"',
  'L"; depth: Usgfw2 step %.4f mm, RF %.5f mm, RF z0 %.2f mm; image rows %d of %d"'),
]

# sampleDlg.cpp, outside the Edan section (exact contexts)
dlg_out = [
 ('st += L" | EDAN ВКЛ: P_cal "', 'st += L" | EDAN ON: P_cal "'),
 ('std::wstring(L"F9: [edan] перечитан — Edan-цепочка ") + (m_edan_on ? L"ВКЛ" : L"выкл") + L"; " + (ch.empty() ? L"константы без изменений" : L"константы: " + ch);',
  'std::wstring(L"F9: [edan] reloaded - Edan chain ") + (m_edan_on ? L"ON" : L"off") + L"; " + (ch.empty() ? L"constants unchanged" : L"constants: " + ch);'),
 ('ch.find(L"ОШИБКА") != std::wstring::npos', 'ch.find(L"ERROR") != std::wstring::npos'),
 ('ScEdanLoadIni(L"старт");', 'ScEdanLoadIni(L"startup");'),
 ('ScEdanSelectCalib(L"старт", true);', 'ScEdanSelectCalib(L"startup", true);'),
 ('ScEdanApply(L"старт", NULL);', 'ScEdanApply(L"startup", NULL);'),
 ('ScEdanSetOn(true, L"старт (ini [edan] enabled=1)");', 'ScEdanSetOn(true, L"startup (ini [edan] enabled=1)");'),
]

# sampleDlg.cpp, Edan section only (from EdIniStr to the end of ScEdanTick)
dlg_in = [
 ('L"ОШИБКА в ini [edan]: " + bad + L" — оставлены прежние константы"', 'L"ERROR in ini [edan]: " + bad + L" - previous constants kept"'),
 ('calib=%s; константы: %s%s%s"', 'calib=%s; constants: %s%s%s"'),
 ('L"(авто)"', 'L"(auto)"'),
 ('L"; изменения: "', 'L"; changes: "'),
 ('L"gain %g..%g шаг %g по умолч. %g, gain_ref %g; dr %g..%g шаг %g по умолч. %g; pivot_gray',
  'L"gain %g..%g step %g default %g, gain_ref %g; dr %g..%g step %g default %g; pivot_gray'),
 ('note = L"задан в ini [edan] calib"', 'note = L"set in ini [edan] calib"'),
 ('note = L"точный"', 'note = L"exact"'),
 ('L"ближайший по фокусу (F%ld вместо F%ld)"', 'L"nearest by focus (F%ld instead of F%ld)"'),
 ('L"ближайший того же датчика (%s МГц P%ld F%ld вместо %s МГц P%ld F%ld)"', 'L"nearest of same probe (%s MHz P%ld F%ld instead of %s MHz P%ld F%ld)"'),
 ('L"ДРУГОЙ ДАТЧИК: файла для «" + pn + L"» нет, взят профиль «" + best->probe + L"» — снимите калибровку (CIRS)"',
  'L"OTHER PROBE: no file for \\"" + pn + L"\\", using profile \\"" + best->probe + L"\\" - run Calibration (CIRS)"'),
 ('L"нет файлов calib_*.csv в " + m_edan_dir + L" — снимите калибровку (CIRS)"', 'L"no calib_*.csv files in " + m_edan_dir + L" - run Calibration (CIRS)"'),
 ('L"; ОШИБКА: "', 'L"; ERROR: "'),
 ('L"[EDAN] [%s] профиль P_cal: датчик «%s» (файл: %s), %s МГц, Power %ld дБ, фокус %ld мм, глубина %ld мм -> %s (%s); T: %s%s"',
  'L"[EDAN] [%s] P_cal profile: probe \\"%s\\" (file: %s), %s MHz, Power %ld dB, focus %ld mm, depth %ld mm -> %s (%s); T: %s%s"'),
 ('chosen.empty() ? L"—" : chosen.c_str()', 'chosen.empty() ? L"-" : chosen.c_str()'),
 ('L" — Edan-цепочка работать не может"', 'L" - Edan chain cannot work"'),
 ('L"ScEdanApply (параметры Edan, ini, заголовок)"', 'L"ScEdanApply (Edan params, ini, title)"'),
 ('L"[EDAN] [%s] Edan-цепочка %s: G %g, DR %g, TGC %s (%s), растр %s; P_cal %s (%s)%s%s", why, m_edan_on ? L"ВКЛ" : L"выкл",',
  'L"[EDAN] [%s] Edan chain %s: G %g, DR %g, TGC %s (%s), raster %s; P_cal %s (%s)%s%s", why, m_edan_on ? L"ON" : L"off",'),
 ('m_edan.raster ? L"Edan" : L"полный"', 'm_edan.raster ? L"Edan" : L"full"'),
 ('msg ? L"; сообщение: " : L""', 'msg ? L"; message: " : L""'),
 ('L"Edan-цепочка: нужен источник Hilbert I+Q (сейчас источник RF — точка %d; вкладка RF Data: «Hilbert transform output (I+Q)»)"',
  'L"Edan chain: needs Hilbert I+Q source (RF source now: point %d; RF Data tab: \\"Hilbert transform output (I+Q)\\")"'),
 ('L"Edan-цепочка не включена: нет профиля P_cal / T — %s"', 'L"Edan chain not enabled: no P_cal / T profile - %s"'),
 ('ScOwnApply(L"Edan-цепочка"); extra = L"; вывод ScInterp (F4) включён";', 'ScOwnApply(L"Edan chain"); extra = L"; ScInterp output (F4) turned on";'),
 ('L"%s: Edan-цепочка ВКЛЮЧЕНА — G %g, DR %g; P_cal %s (%s)%s"', 'L"%s: Edan chain ON - G %g, DR %g; P_cal %s (%s)%s"'),
 ('L"%s: Edan-цепочка выключена — вывод ScInterp снова по строкам Usgfw2"', 'L"%s: Edan chain off - ScInterp output back to Usgfw2 lines"'),
 ('L"OnScEdan (вкладка Edan)"', 'L"OnScEdan (Edan tab)"'),
 ('L"растр Edan ВКЛ (0,151 × 0,0641 мм, сглаживание)" : L"растр Edan выкл — полная детализация, без сглаживания"',
  'L"Edan raster ON (0.151 x 0.0641 mm, smoothing)" : L"Edan raster off - full detail, no smoothing"'),
 ('L"Edan: режим TGC — %s", p.tgcMode ? L"pou (как Edan, по умолчанию)" : L"bump (только для сравнения)"',
  'L"Edan: TGC mode - %s", p.tgcMode ? L"pou (as Edan, default)" : L"bump (comparison only)"'),
 ('ScEdanApply(L"вкладка",', 'ScEdanApply(L"tab",'),
 ('ScEdanSetOn(l != 0, L"галка")', 'ScEdanSetOn(l != 0, L"checkbox")'),
 ('L"Edan: TGC = 0 (все %d ползунков)"', 'L"Edan: TGC = 0 (all %d sliders)"'),
 ('L"Калибровка (CIRS): нужен источник Hilbert I+Q (сейчас точка %d)"', 'L"Calibration (CIRS): needs Hilbert I+Q source (now point %d)"'),
 ('L"калибровка"', 'L"calibration"', 8),
 ('L"Калибровка (CIRS): не начата — %s"', 'L"Calibration (CIRS): not started - %s"'),
 ('L"Калибровка: запись 20 кадров…"', 'L"Calibration: recording 20 frames..."'),
 ('L"Калибровка (CIRS): запись 20 кадров… датчик неподвижно на фантоме (%s, %s МГц, P%ld, F%ld мм)"',
  'L"Calibration (CIRS): recording 20 frames... hold the probe still on the phantom (%s, %s MHz, P%ld, F%ld mm)"'),
 ('L"OnScEdanCalib (запись профиля)"', 'L"OnScEdanCalib (profile save)"'),
 ('L"Калибровка (CIRS): 20 кадров"', 'L"Calibration (CIRS): 20 frames"', 2),
 ('L"ошибка калибровки (CIRS): %s", err.empty() ? L"профиль не рассчитан"', 'L"calibration error (CIRS): %s", err.empty() ? L"profile not computed"'),
 ('L"ошибка калибровки (CIRS): не удалось создать %s"', 'L"calibration error (CIRS): cannot create %s"'),
 ('L"ошибка калибровки (CIRS): ошибка записи %s"', 'L"calibration error (CIRS): write error %s"'),
 ('L"[EDAN] калибровка записана: %s (%d кадров, %d точек профиля, P(12–20 мм) по файлу ниже)"',
  'L"[EDAN] calibration saved: %s (%d frames, %d profile points; P(12-20 mm) see the file selection below)"'),
 ('L"записано: %s, %d кадров (калибровка CIRS); P_cal теперь %s (%s)"', 'L"saved: %s, %d frames (CIRS calibration); P_cal now %s (%s)"'),
 ('L"НЕ Hilbert I+Q (точка " + std::to_wstring((int)rf_data_source_point_id) + L") — нужен Hilbert I+Q"',
  'L"NOT Hilbert I+Q (point " + std::to_wstring((int)rf_data_source_point_id) + L") - Hilbert I+Q needed"'),
 ('L"%s; кадров Edan %lld, I/Q получено %lld; расчёт %.2f / макс %.2f мс; вход %d×%d (dz %.5f, dx %.4f мм) -> %d×%d (%.4f × %.4f мм); G %g DR %g; P_cal %s (%s)%s%s"',
  'L"%s; Edan frames %lld, I/Q received %lld; compute %.2f / max %.2f ms; input %dx%d (dz %.5f, dx %.4f mm) -> %dx%d (%.4f x %.4f mm); G %g DR %g; P_cal %s (%s)%s%s"'),
 ('s.on ? L"ВКЛ" : L"выкл", s.frames', 's.on ? L"ON" : L"off", s.frames'),
 ('L"; ПРОБЛЕМА: "', 'L"; PROBLEM: "'),
 ('m_edan_on ? L"Edan-цепочка: ВКЛ" : L"Edan-цепочка: выкл (F2)"', 'm_edan_on ? L"Edan chain: ON" : L"Edan chain: off (F2)"'),
 ('L" — вывод ScInterp выключен (F4), картинки нет"', 'L" - ScInterp output is off (F4), no image"'),
 ('L"\\nИсточник RF: "', 'L"\\nRF source: "'),
 ('std::wstring(L"—") : EdFileName(m_edan_calib_file)', 'std::wstring(L"-") : EdFileName(m_edan_calib_file)'),
 ('L"\\nКадр I/Q: %d точек × %d лучей (dz %.4f, dx %.3f мм) -> растр %d×%d\\nРасчёт: %.2f / макс %.2f мс; кадров %lld"',
  'L"\\nI/Q frame: %d samples x %d beams (dz %.4f, dx %.3f mm) -> raster %dx%d\\nCompute: %.2f / max %.2f ms; frames %lld"'),
 ('L"\\nПРОБЛЕМА: "', 'L"\\nPROBLEM: "'),
 ('L"ScEdanTick (Edan-цепочка)"', 'L"ScEdanTick (Edan chain)"'),
 ('L"ошибка калибровки (CIRS): за 15 с пришло %d кадров Hilbert I+Q из 20 — отменено (идёт ли сканирование? источник RF — Hilbert I+Q?)"',
  'L"calibration error (CIRS): only %d of 20 Hilbert I+Q frames in 15 s - cancelled (is scanning running? is RF source Hilbert I+Q?)"'),
 ('L"Калибровка: собрано %d / 20…" : L"Калибровка: расчёт профиля…"', 'L"Calibration: collected %d / 20..." : L"Calibration: computing profile..."'),
 ('L"Edan-цепочка выключена: источник RF сменился (точка %d), нужен Hilbert I+Q"', 'L"Edan chain off: RF source changed (point %d), Hilbert I+Q needed"'),
 ('ScEdanApply(L"источник RF",', 'ScEdanApply(L"RF source",'),
 ('L"смена датчика / частоты / мощности / фокуса"', 'L"probe / frequency / power / focus change"'),
 ('L"Edan: профиль P_cal — %s (%s)"', 'L"Edan: P_cal profile - %s (%s)"'),
 ('ScEdanApply(L"профиль",', 'ScEdanApply(L"profile",'),
]

ok = True
ok &= fix(S + 'ScEdanPage.cpp', page)
ok &= fix(S + 'EdanChain.cpp', chain)
ok &= fix(S + 'ScDisplay.cpp', disp)
ok &= fix(S + 'sampleDlg.cpp', dlg_out)
ok &= fix(S + 'sampleDlg.cpp', dlg_in, region=('static std::wstring EdIniStr(', None))
sys.exit(0 if ok else 1)
