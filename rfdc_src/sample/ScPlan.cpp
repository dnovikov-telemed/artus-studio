// ScPlan.cpp — см. ScPlan.h. Свой маленький разборщик JSON (объекты, массивы, строки, числа, true/false/null).
#include "stdafx.h"
#include "ScPlan.h"
#include <map>
#include <memory>
#include <cwctype>
#include <cmath>

// ---------------------------------------------------------------- UTF-8
std::string ScUtf8(const std::wstring& s)
{
	if (s.empty()) return std::string();
	int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0, NULL, NULL);
	std::string r(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &r[0], n, NULL, NULL);
	return r;
}

std::wstring ScFromUtf8(const std::string& s)
{
	if (s.empty()) return std::wstring();
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
	std::wstring r(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &r[0], n);
	return r;
}

std::string ScJsonStr(const std::wstring& s)
{
	std::string u = ScUtf8(s), r = "\"";
	for (unsigned char c : u)
	{
		if (c == '"') r += "\\\"";
		else if (c == '\\') r += "\\\\";
		else if (c == '\n') r += "\\n";
		else if (c == '\r') r += "\\r";
		else if (c == '\t') r += "\\t";
		else if (c < 0x20) { char b[8]; sprintf_s(b, "\\u%04x", c); r += b; }
		else r += (char)c;
	}
	return r + "\"";
}

// ---------------------------------------------------------------- JSON
namespace {

struct JVal
{
	enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
	bool b = false; double n = 0; std::wstring s;
	std::vector<JVal> a;
	std::vector<std::pair<std::wstring, JVal>> o;   // порядок ключей как в файле
};

class JParser
{
public:
	explicit JParser(const std::string& s) : p(s.c_str()), b(s.c_str()), e(s.c_str() + s.size()) {}
	bool Parse(JVal& v, std::wstring& err)
	{
		if (e - p >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
		if (!Value(v, 0)) { err = m_err; return false; }
		Ws();
		if (p != e) { Fail(L"лишний текст после конца JSON"); err = m_err; return false; }
		return true;
	}
private:
	const char* p; const char* b; const char* e;
	std::wstring m_err;
	bool Fail(const wchar_t* what)
	{
		int line = 1, col = 1;
		for (const char* q = b; q < p && q < e; q++) { if (*q == '\n') { line++; col = 1; } else col++; }
		wchar_t buf[256]; swprintf_s(buf, L"ошибка JSON (строка %d, позиция %d): %s", line, col, what);
		if (m_err.empty()) m_err = buf;
		return false;
	}
	void Ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++; }
	bool Lit(const char* w) { size_t n = strlen(w); if ((size_t)(e - p) >= n && strncmp(p, w, n) == 0) { p += n; return true; } return false; }
	bool Value(JVal& v, int depth)
	{
		if (depth > 32) return Fail(L"слишком глубокая вложенность");
		Ws();
		if (p >= e) return Fail(L"неожиданный конец файла");
		char c = *p;
		if (c == '{') return Obj(v, depth);
		if (c == '[') return Arr(v, depth);
		if (c == '"') { v.t = JVal::STR; return Str(v.s); }
		if (c == '-' || (c >= '0' && c <= '9')) return Num(v);
		if (Lit("true")) { v.t = JVal::BOOL; v.b = true; return true; }
		if (Lit("false")) { v.t = JVal::BOOL; v.b = false; return true; }
		if (Lit("null")) { v.t = JVal::NUL; return true; }
		return Fail(L"ожидалось значение");
	}
	bool Num(JVal& v)
	{
		const char* s = p;
		if (*p == '-') p++;
		if (p >= e || !(*p >= '0' && *p <= '9')) return Fail(L"неверное число");
		while (p < e && *p >= '0' && *p <= '9') p++;
		if (p < e && *p == '.') { p++; if (p >= e || !(*p >= '0' && *p <= '9')) return Fail(L"неверное число"); while (p < e && *p >= '0' && *p <= '9') p++; }
		if (p < e && (*p == 'e' || *p == 'E')) { p++; if (p < e && (*p == '+' || *p == '-')) p++; if (p >= e || !(*p >= '0' && *p <= '9')) return Fail(L"неверное число"); while (p < e && *p >= '0' && *p <= '9') p++; }
		v.t = JVal::NUM; v.n = atof(std::string(s, p).c_str());
		return true;
	}
	static int Hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
	bool Str(std::wstring& out)
	{
		p++;   // "
		std::string u;
		while (true)
		{
			if (p >= e) return Fail(L"незакрытая строка");
			char c = *p++;
			if (c == '"') break;
			if ((unsigned char)c < 0x20) return Fail(L"управляющий символ внутри строки");
			if (c != '\\') { u += c; continue; }
			if (p >= e) return Fail(L"незакрытая строка");
			char x = *p++;
			switch (x)
			{
			case '"': u += '"'; break; case '\\': u += '\\'; break; case '/': u += '/'; break;
			case 'b': u += '\b'; break; case 'f': u += '\f'; break; case 'n': u += '\n'; break;
			case 'r': u += '\r'; break; case 't': u += '\t'; break;
			case 'u':
			{
				if (e - p < 4) return Fail(L"неверная последовательность \\u");
				int cp = 0;
				for (int i = 0; i < 4; i++) { int h = Hex(p[i]); if (h < 0) return Fail(L"неверная последовательность \\u"); cp = cp * 16 + h; }
				p += 4;
				std::wstring w(1, (wchar_t)cp);
				u += ScUtf8(w);
				break;
			}
			default: return Fail(L"неизвестная escape-последовательность");
			}
		}
		out = ScFromUtf8(u);
		return true;
	}
	bool Arr(JVal& v, int depth)
	{
		p++; v.t = JVal::ARR;
		Ws();
		if (p < e && *p == ']') { p++; return true; }
		while (true)
		{
			JVal it;
			if (!Value(it, depth + 1)) return false;
			v.a.push_back(std::move(it));
			Ws();
			if (p < e && *p == ',') { p++; continue; }
			if (p < e && *p == ']') { p++; return true; }
			return Fail(L"ожидалась ',' или ']'");
		}
	}
	bool Obj(JVal& v, int depth)
	{
		p++; v.t = JVal::OBJ;
		Ws();
		if (p < e && *p == '}') { p++; return true; }
		while (true)
		{
			Ws();
			if (p >= e || *p != '"') return Fail(L"ожидалось имя ключа в кавычках");
			std::wstring k;
			if (!Str(k)) return false;
			for (auto& kv : v.o) if (kv.first == k) return Fail((L"ключ повторяется: " + k).c_str());
			Ws();
			if (p >= e || *p != ':') return Fail(L"ожидалось ':'");
			p++;
			JVal it;
			if (!Value(it, depth + 1)) return false;
			v.o.emplace_back(k, std::move(it));
			Ws();
			if (p < e && *p == ',') { p++; continue; }
			if (p < e && *p == '}') { p++; return true; }
			return Fail(L"ожидалась ',' или '}'");
		}
	}
};

std::wstring Lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
std::wstring Trim(const std::wstring& s)
{
	size_t a = s.find_first_not_of(L" \t"), z = s.find_last_not_of(L" \t");
	return a == std::wstring::npos ? std::wstring() : s.substr(a, z - a + 1);
}
const wchar_t* TypeName(const JVal& v)
{
	switch (v.t) { case JVal::NUL: return L"null"; case JVal::BOOL: return L"true/false"; case JVal::NUM: return L"число";
	case JVal::STR: return L"строка"; case JVal::ARR: return L"массив"; default: return L"объект"; }
}
bool IsInt(const JVal& v) { return v.t == JVal::NUM && std::floor(v.n) == v.n && std::fabs(v.n) < 1e9; }

} // namespace

// ---------------------------------------------------------------- имена
const wchar_t* ScPlanKernelId(int k)
{
	switch (k) { case SCPK_NATIVE: return L"native"; case SCPK_BILINEAR: return L"bilinear"; case SCPK_CATROM: return L"catrom";
	case SCPK_LANCZOS2: return L"lanczos2"; case SCPK_LANCZOS3: return L"lanczos3"; default: return L""; }
}

std::wstring ScPlanDensityName(long v)
{
	// те же названия, что в CBControls::B_LinesDensityUpdateGUI (LINE_DENSITY_* в Usgfw2_h.h:23866–23871)
	switch (v) { case 8: return L"Low"; case 14: return L"Medium S"; case 16: return L"Medium"; case 22: return L"Standard S";
	case 24: return L"Standard"; case 32: return L"High"; }
	wchar_t b[32]; swprintf_s(b, L"%ld", v >= 1000 ? v - 1000 : v); return b;
}

std::wstring ScPlanStep::Describe() const
{
	wchar_t b[128];
	std::wstring s;
	switch (op)
	{
	case SCP_SET:
		if (hasDensity) s += L"плотность " + densityName;
		if (hasDepth) { swprintf_s(b, L"глубина %ld мм", depthMm); if (!s.empty()) s += L", "; s += b; }
		if (kernel != SCPK_NONE) { if (!s.empty()) s += L", "; s += L"ядро "; s += ScPlanKernelId(kernel); }
		if (displayOwn >= 0) { if (!s.empty()) s += L", "; s += displayOwn ? L"вывод ScInterp вкл" : L"вывод ScInterp выкл"; }
		if (native >= 0) { if (!s.empty()) s += L", "; s += native ? L"картинка Usgfw2 tiny" : L"картинка Usgfw2 full"; }
		if (faPreset >= 0) { if (!s.empty()) s += L", "; s += L"FA набор "; s += (wchar_t)(L'A' + faPreset); }
		if (faOn >= 0) { if (!s.empty()) s += L", "; s += faOn ? L"FA вкл" : L"FA выкл"; }
		if (faTau >= 0) { swprintf_s(b, L"τ %.2f с", faTau); if (!s.empty()) s += L", "; s += b; }
		if (faThr >= 0) { swprintf_s(b, L"T %.1f", faThr); if (!s.empty()) s += L", "; s += b; }
		if (faWin >= 0) { swprintf_s(b, L"окно %.2f мм", faWin); if (!s.empty()) s += L", "; s += b; }
		return L"выставить: " + s;
	case SCP_MEASURE:
		swprintf_s(b, L"замер производительности %.0f с", seconds);
		return b;
	case SCP_RECORD_INPUT:
		swprintf_s(b, L" (%.0f с, шагов сценария %d)", seconds, (int)script.size());
		return L"запись входа «" + label + L"»" + b;
	case SCP_RECORD:
		swprintf_s(b, L" (%d кадров)", frames);
		return L"запись серии «" + label + L"»" + b;
	case SCP_OPERATOR:
		return L"ждёт оператора: " + message;
	case SCP_WAIT:
		swprintf_s(b, L"пауза %.0f с", seconds);
		return b;
	}
	return L"?";
}

// ---------------------------------------------------------------- разбор плана
bool ScParsePlan(const std::string& utf8, const ScPlanLimits& lim, ScPlan& out, std::wstring& err)
{
	out = ScPlan();
	JVal root;
	if (!JParser(utf8).Parse(root, err)) return false;
	if (root.t != JVal::OBJ) { err = L"план должен быть JSON-объектом { ... }"; return false; }

	const JVal* steps = nullptr;
	for (auto& kv : root.o)
	{
		const std::wstring& k = kv.first; const JVal& v = kv.second;
		if (k == L"plan_id" || k == L"experiment" || k == L"description")
		{
			if (v.t != JVal::STR) { err = L"ключ \"" + k + L"\": нужна строка, а здесь " + TypeName(v); return false; }
			(k == L"plan_id" ? out.planId : k == L"experiment" ? out.experiment : out.description) = v.s;
		}
		else if (k == L"frames_per_series")
		{
			if (!IsInt(v) || v.n < 1 || v.n > 200) { err = L"frames_per_series: нужно целое от 1 до 200"; return false; }
			out.framesPerSeries = (int)v.n;
		}
		else if (k == L"settle_frames")
		{
			if (!IsInt(v) || v.n < 0 || v.n > 1000) { err = L"settle_frames: нужно целое от 0 до 1000"; return false; }
			out.settleFrames = (int)v.n;
		}
		else if (k == L"steps")
		{
			if (v.t != JVal::ARR) { err = L"steps: нужен массив шагов"; return false; }
			steps = &v;
		}
		else { err = L"неизвестный ключ верхнего уровня \"" + k + L"\" (разрешены: plan_id, experiment, description, frames_per_series, settle_frames, steps)"; return false; }
	}
	if (Trim(out.planId).empty()) { err = L"нет plan_id"; return false; }
	if (!steps || steps->a.empty()) { err = L"нет шагов (steps пуст или отсутствует)"; return false; }
	if (steps->a.size() > 500) { err = L"слишком много шагов (больше 500)"; return false; }

	int idx = 0;
	for (const JVal& sv : steps->a)
	{
		idx++;
		wchar_t pre[64]; swprintf_s(pre, L"шаг %d: ", idx);
		if (sv.t != JVal::OBJ) { err = std::wstring(pre) + L"нужен объект { \"op\": ... }"; return false; }
		ScPlanStep st; st.index = idx;
		const JVal* op = nullptr;
		for (auto& kv : sv.o) if (kv.first == L"op") op = &kv.second;
		if (!op || op->t != JVal::STR) { err = std::wstring(pre) + L"нет \"op\" (set | record | operator | wait)"; return false; }
		std::wstring ops = op->s;
		if (ops == L"set") st.op = SCP_SET;
		else if (ops == L"record") st.op = SCP_RECORD;
		else if (ops == L"operator") st.op = SCP_OPERATOR;
		else if (ops == L"wait") st.op = SCP_WAIT;
		else if (ops == L"measure") st.op = SCP_MEASURE;
		else if (ops == L"record_input") st.op = SCP_RECORD_INPUT;
		else { err = std::wstring(pre) + L"неизвестная операция \"" + ops + L"\" (разрешены: set, record, operator, wait, measure, record_input)"; return false; }

		bool hasLabel = false, hasMsg = false, hasSec = false;
		for (auto& kv : sv.o)
		{
			const std::wstring& k = kv.first; const JVal& v = kv.second;
			if (k == L"op") continue;
			if (st.op == SCP_SET && k == L"density")
			{
				// имя (Low, Medium S, ...) или число (значение IUsgLineDensity)
				long val = -1; std::wstring shown;
				if (v.t == JVal::STR)
				{
					std::wstring want = Lower(Trim(v.s));
					for (auto& d : lim.densities) if (Lower(d.name) == want) { val = d.value; shown = d.name; }
					if (val < 0)
					{
						std::wstring all;
						for (auto& d : lim.densities) { if (!all.empty()) all += L", "; all += d.name; }
						err = std::wstring(pre) + L"плотность \"" + v.s + L"\" недопустима; у контрола Lines Density допустимы: "
							+ (all.empty() ? L"(контрол недоступен — сканирование B не запущено?)" : all);
						return false;
					}
				}
				else if (IsInt(v))
				{
					for (auto& d : lim.densities) if (d.value == (long)v.n) { val = d.value; shown = d.name; }
					if (val < 0) { wchar_t b[64]; swprintf_s(b, L"плотность %ld недопустима (нет в списке контрола)", (long)v.n); err = std::wstring(pre) + b; return false; }
				}
				else { err = std::wstring(pre) + L"density: нужна строка (Low, Medium, ...) или число"; return false; }
				st.hasDensity = true; st.densityValue = val; st.densityName = shown;
			}
			else if (st.op == SCP_SET && k == L"depth_mm")
			{
				if (!IsInt(v)) { err = std::wstring(pre) + L"depth_mm: нужно целое число мм"; return false; }
				bool ok = false;
				for (long d : lim.depths) if (d == (long)v.n) ok = true;
				if (!ok)
				{
					std::wstring all;
					for (long d : lim.depths) { wchar_t b[16]; swprintf_s(b, L"%ld", d); if (!all.empty()) all += L", "; all += b; }
					wchar_t b[64]; swprintf_s(b, L"глубина %ld мм недопустима; допустимы: ", (long)v.n);
					err = std::wstring(pre) + b + (all.empty() ? L"(контрол недоступен — сканирование B не запущено?)" : all);
					return false;
				}
				st.hasDepth = true; st.depthMm = (long)v.n;
			}
			else if (st.op == SCP_SET && k == L"kernel")
			{
				if (v.t != JVal::STR) { err = std::wstring(pre) + L"kernel: нужна строка"; return false; }
				std::wstring kk = Lower(Trim(v.s));
				int kv2 = SCPK_NONE;
				for (int i = SCPK_NATIVE; i <= SCPK_LANCZOS3; i++) if (kk == ScPlanKernelId(i)) kv2 = i;
				if (kv2 == SCPK_NONE) { err = std::wstring(pre) + L"ядро \"" + v.s + L"\" недопустимо (разрешены: native, bilinear, catrom, lanczos2, lanczos3)"; return false; }
				st.kernel = kv2;
			}
			else if (st.op == SCP_SET && k == L"display_own")
			{
				// только вывод ScInterp в главном окне (TASK_rfdc_own_display.md п.2.2)
				if (v.t == JVal::BOOL) st.displayOwn = v.b ? 1 : 0;
				else if (IsInt(v) && (v.n == 0 || v.n == 1)) st.displayOwn = (int)v.n;
				else { err = std::wstring(pre) + L"display_own: нужно 0 или 1"; return false; }
			}
			else if (st.op == SCP_SET && k == L"native")
			{
				std::wstring nv = v.t == JVal::STR ? Lower(Trim(v.s)) : L"";
				if (nv == L"full") st.native = 0;
				else if (nv == L"tiny") st.native = 1;
				else { err = std::wstring(pre) + L"native: нужно \"full\" или \"tiny\""; return false; }
			}
			else if (st.op == SCP_SET && k == L"fa_on")
			{
				if (v.t == JVal::BOOL) st.faOn = v.b ? 1 : 0;
				else if (IsInt(v) && (v.n == 0 || v.n == 1)) st.faOn = (int)v.n;
				else { err = std::wstring(pre) + L"fa_on: нужно 0 или 1"; return false; }
			}
			else if (st.op == SCP_SET && (k == L"fa_tau" || k == L"fa_thr" || k == L"fa_win"))
			{
				const double lo = k == L"fa_tau" ? 0.05 : k == L"fa_thr" ? 1.0 : 0.5, hi = k == L"fa_tau" ? 1.5 : k == L"fa_thr" ? 40.0 : 3.0;   // fa_thr: simple — уровни 1..40, sigma/zones — σt (ограничится 1..10)
				if (v.t != JVal::NUM || v.n < lo - 1e-9 || v.n > hi + 1e-9)
				{ wchar_t b2[96]; swprintf_s(b2, L": нужно число от %g до %g", lo, hi); err = std::wstring(pre) + k + b2; return false; }
				(k == L"fa_tau" ? st.faTau : k == L"fa_thr" ? st.faThr : st.faWin) = v.n;
			}
			else if (st.op == SCP_SET && k == L"fa_preset")
			{
				std::wstring pv = v.t == JVal::STR ? Trim(v.s) : L"";
				if (pv == L"A" || pv == L"a") st.faPreset = 0;
				else if (pv == L"B" || pv == L"b") st.faPreset = 1;
				else if (pv == L"C" || pv == L"c") st.faPreset = 2;
				else { err = std::wstring(pre) + L"fa_preset: нужно \"A\", \"B\" или \"C\""; return false; }
			}
			else if (st.op == SCP_MEASURE && k == L"seconds")
			{
				if (v.t != JVal::NUM || v.n < 5 || v.n > 60) { err = std::wstring(pre) + L"measure: seconds — число от 5 до 60"; return false; }
				st.seconds = v.n; hasSec = true;
			}
			else if (st.op == SCP_RECORD_INPUT && k == L"label")
			{
				if (v.t != JVal::STR || Trim(v.s).empty() || Trim(v.s).size() > 64) { err = std::wstring(pre) + L"label: строка от 1 до 64 символов"; return false; }
				st.label = Trim(v.s); hasLabel = true;
			}
			else if (st.op == SCP_RECORD_INPUT && k == L"script")
			{
				if (v.t != JVal::ARR || v.a.empty() || v.a.size() > 50) { err = std::wstring(pre) + L"script: нужен массив шагов [[\"текст\", секунды], ...] (от 1 до 50)"; return false; }
				double sum = 0; int si = 0;
				for (const JVal& it : v.a)
				{
					si++;
					wchar_t sp[48]; swprintf_s(sp, L"script, шаг %d: ", si);
					if (it.t != JVal::ARR || it.a.size() != 2 || it.a[0].t != JVal::STR || it.a[1].t != JVal::NUM)
					{ err = std::wstring(pre) + sp + L"нужно [\"текст\", секунды]"; return false; }
					if (Trim(it.a[0].s).empty()) { err = std::wstring(pre) + sp + L"пустой текст"; return false; }
					if (it.a[1].n <= 0) { err = std::wstring(pre) + sp + L"секунды должны быть больше 0"; return false; }
					st.script.emplace_back(Trim(it.a[0].s), it.a[1].n);
					sum += it.a[1].n;
				}
				if (sum > 60.0 + 1e-9) { wchar_t b2[96]; swprintf_s(b2, L"script: сумма секунд %.1f больше 60", sum); err = std::wstring(pre) + b2; return false; }
				st.seconds = sum; hasSec = true;
			}
			else if (st.op == SCP_RECORD && k == L"label")
			{
				if (v.t != JVal::STR) { err = std::wstring(pre) + L"label: нужна строка"; return false; }
				std::wstring l = Trim(v.s);
				if (l.empty() || l.size() > 64) { err = std::wstring(pre) + L"label: от 1 до 64 символов"; return false; }
				st.label = l; hasLabel = true;
			}
			else if (st.op == SCP_RECORD && k == L"frames")
			{
				if (!IsInt(v) || v.n < 1 || v.n > 200) { err = std::wstring(pre) + L"frames: нужно целое от 1 до 200"; return false; }
				st.frames = (int)v.n;
			}
			else if (st.op == SCP_OPERATOR && k == L"message")
			{
				if (v.t != JVal::STR || Trim(v.s).empty()) { err = std::wstring(pre) + L"message: нужна непустая строка"; return false; }
				st.message = v.s; hasMsg = true;
			}
			else if (st.op == SCP_WAIT && k == L"seconds")
			{
				if (v.t != JVal::NUM || v.n < 0 || v.n > 3600) { err = std::wstring(pre) + L"seconds: нужно число от 0 до 3600"; return false; }
				st.seconds = v.n; hasSec = true;
			}
			else
			{
				const wchar_t* allowed = st.op == SCP_SET ? L"density, depth_mm, kernel, display_own, native, fa_on, fa_tau, fa_thr, fa_win, fa_preset" : st.op == SCP_RECORD ? L"label, frames"
					: st.op == SCP_OPERATOR ? L"message" : st.op == SCP_RECORD_INPUT ? L"label, script" : L"seconds";
				err = std::wstring(pre) + L"ключ \"" + k + L"\" запрещён для op=" + ops + L" (разрешены: op, " + allowed
					+ L"). План не может менять ничего, кроме плотности линий, глубины, ядра интерполятора, числа кадров и режима вывода ScInterp.";
				return false;
			}
		}
		if (st.op == SCP_SET && !st.hasDensity && !st.hasDepth && st.kernel == SCPK_NONE && st.displayOwn < 0 && st.native < 0
			&& st.faOn < 0 && st.faTau < 0 && st.faThr < 0 && st.faWin < 0 && st.faPreset < 0)
		{ err = std::wstring(pre) + L"set без параметров (нужно density, depth_mm, kernel, display_own, native или fa_*)"; return false; }
		if (st.op == SCP_MEASURE && !hasSec) { err = std::wstring(pre) + L"measure без seconds"; return false; }
		if (st.op == SCP_RECORD_INPUT && (!hasLabel || !hasSec)) { err = std::wstring(pre) + L"record_input: нужны label и script"; return false; }
		if (st.op == SCP_RECORD && !hasLabel) { err = std::wstring(pre) + L"record без label"; return false; }
		if (st.op == SCP_OPERATOR && !hasMsg) { err = std::wstring(pre) + L"operator без message"; return false; }
		if (st.op == SCP_WAIT && !hasSec) { err = std::wstring(pre) + L"wait без seconds"; return false; }
		out.steps.push_back(st);
	}
	// число кадров по умолчанию — после разбора всего объекта (frames_per_series может идти после steps)
	for (auto& st : out.steps) if (st.op == SCP_RECORD && st.frames == 0) st.frames = out.framesPerSeries;
	return true;
}
