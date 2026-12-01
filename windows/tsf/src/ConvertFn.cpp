#include "ConvertFn.h"

#include "ConvertLogic.h"
#include "Globals.h"
#include "Settings.h"
#include "TextService.h"

#include <vector>

namespace {

class CandidateString : public ITfCandidateString {
public:
    CandidateString(ULONG index, std::wstring text) : index_(index), text_(std::move(text)) {
        DllAddRef();
    }
    ~CandidateString() { DllRelease(); }

    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfCandidateString)) {
            *ppvObj = static_cast<ITfCandidateString *>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override {
        LONG c = InterlockedDecrement(&ref_);
        if (c == 0) delete this;
        return c;
    }
    STDMETHODIMP GetString(BSTR *pbstr) override {
        if (!pbstr) return E_INVALIDARG;
        *pbstr = SysAllocString(text_.c_str());
        return *pbstr ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP GetIndex(ULONG *pnIndex) override {
        if (!pnIndex) return E_INVALIDARG;
        *pnIndex = index_;
        return S_OK;
    }

private:
    ULONG index_;
    std::wstring text_;
    LONG ref_ = 1;
};

class CandidateEnum : public IEnumTfCandidates {
public:
    CandidateEnum(std::vector<std::wstring> items, ULONG index)
        : items_(std::move(items)), index_(index) {
        DllAddRef();
    }
    ~CandidateEnum() { DllRelease(); }

    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IEnumTfCandidates)) {
            *ppvObj = static_cast<IEnumTfCandidates *>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override {
        LONG c = InterlockedDecrement(&ref_);
        if (c == 0) delete this;
        return c;
    }
    STDMETHODIMP Next(ULONG ulCount, ITfCandidateString **ppCand, ULONG *pcFetched) override {
        if (!ppCand) return E_INVALIDARG;
        ULONG got = 0;
        while (got < ulCount && index_ < items_.size()) {
            auto *cs = new (std::nothrow) CandidateString(index_, items_[index_]);
            ++index_;
            if (!cs) break;
            ppCand[got++] = cs;
        }
        if (pcFetched) *pcFetched = got;
        return got == ulCount ? S_OK : S_FALSE;
    }
    STDMETHODIMP Skip(ULONG ulCount) override {
        const ULONG n = static_cast<ULONG>(items_.size());
        if (index_ >= n) return S_FALSE;
        const ULONG remain = n - index_;
        if (ulCount >= remain) {
            index_ = n;
            return S_FALSE;
        }
        index_ += ulCount;
        return S_OK;
    }
    STDMETHODIMP Reset() override {
        index_ = 0;
        return S_OK;
    }
    STDMETHODIMP Clone(IEnumTfCandidates **ppEnum) override {
        if (!ppEnum) return E_INVALIDARG;
        *ppEnum = new (std::nothrow) CandidateEnum(items_, index_);
        return *ppEnum ? S_OK : E_OUTOFMEMORY;
    }

private:
    std::vector<std::wstring> items_;
    ULONG index_;
    LONG ref_ = 1;
};

class CandidateList : public ITfCandidateList {
public:
    CandidateList(TextService *service, ITfRange *range, std::vector<std::wstring> items,
                  std::vector<int> directions)
        : service_(service), items_(std::move(items)), directions_(std::move(directions)) {
        service_->AddRef();
        range_ = range;
        if (range_) range_->AddRef();
        DllAddRef();
    }
    ~CandidateList() {
        if (range_) range_->Release();
        service_->Release();
        DllRelease();
    }

    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfCandidateList)) {
            *ppvObj = static_cast<ITfCandidateList *>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override {
        LONG c = InterlockedDecrement(&ref_);
        if (c == 0) delete this;
        return c;
    }
    STDMETHODIMP EnumCandidates(IEnumTfCandidates **ppEnum) override {
        if (!ppEnum) return E_INVALIDARG;
        *ppEnum = new (std::nothrow) CandidateEnum(items_, 0);
        return *ppEnum ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP GetCandidate(ULONG nIndex, ITfCandidateString **ppCand) override {
        if (!ppCand || nIndex >= items_.size()) return E_INVALIDARG;
        *ppCand = new (std::nothrow) CandidateString(nIndex, items_[nIndex]);
        return *ppCand ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP GetCandidateNum(ULONG *pnCnt) override {
        if (!pnCnt) return E_INVALIDARG;
        *pnCnt = static_cast<ULONG>(items_.size());
        return S_OK;
    }
    STDMETHODIMP SetResult(ULONG nIndex, TfCandidateResult imcr) override {
        if (imcr != CAND_SELECTED || nIndex >= directions_.size() || !range_) return S_OK;
        return service_->ApplyConvertToRange(range_, directions_[nIndex]);
    }

private:
    TextService *service_;
    ITfRange *range_ = nullptr;
    std::vector<std::wstring> items_;
    std::vector<int> directions_;
    LONG ref_ = 1;
};

}  // namespace

ConvertFnReconversion::ConvertFnReconversion(TextService *service) : service_(service) {
    service_->AddRef();
    DllAddRef();
}

ConvertFnReconversion::~ConvertFnReconversion() {
    service_->Release();
    DllRelease();
}

STDMETHODIMP ConvertFnReconversion::QueryInterface(REFIID riid, void **ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfFunction) ||
        IsEqualIID(riid, IID_ITfFnReconversion)) {
        *ppvObj = static_cast<ITfFnReconversion *>(this);
    } else {
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) ConvertFnReconversion::AddRef() { return InterlockedIncrement(&ref_); }

STDMETHODIMP_(ULONG) ConvertFnReconversion::Release() {
    LONG c = InterlockedDecrement(&ref_);
    if (c == 0) delete this;
    return c;
}

STDMETHODIMP ConvertFnReconversion::GetDisplayName(BSTR *pbstrName) {
    if (!pbstrName) return E_INVALIDARG;
    *pbstrName = SysAllocString(L"T-Time Convert");
    return *pbstrName ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP ConvertFnReconversion::QueryRange(ITfRange *pRange, ITfRange **ppNewRange,
                                               BOOL *pfConvertable) {
    if (!pRange || !pfConvertable) return E_INVALIDARG;
    *pfConvertable = FALSE;
    if (ppNewRange) *ppNewRange = nullptr;

    std::wstring text = service_->ReadRangeTextSync(pRange);
    if (text.empty()) return S_OK;

    // Tibetan script, or plain ASCII (Wylie). Other scripts are not ours to convert.
    bool ok = ttime_convert_logic::ContainsTibetan(text);
    if (!ok) {
        ok = true;
        for (wchar_t c : text) {
            if (c >= 0x80) {
                ok = false;
                break;
            }
        }
    }
    if (!ok) return S_OK;

    *pfConvertable = TRUE;
    if (ppNewRange) {
        if (FAILED(pRange->Clone(ppNewRange)) || !*ppNewRange) {
            *pfConvertable = FALSE;
            return E_FAIL;
        }
    }
    return S_OK;
}

STDMETHODIMP ConvertFnReconversion::GetReconversion(ITfRange *pRange,
                                                    ITfCandidateList **ppCandList) {
    if (!pRange || !ppCandList) return E_INVALIDARG;
    *ppCandList = nullptr;

    std::wstring text = service_->ReadRangeTextSync(pRange);
    if (text.empty()) return E_FAIL;

    const bool pre = ttime_settings::OutputPrecomposed();
    using Dir = ttime_convert_logic::Direction;
    // Offer the Auto-resolved conversion, plus the opposite direction — not a
    // duplicate Auto / ToTibetan / ToWylie triple.
    auto resolved = ttime_convert_logic::Convert(text, Dir::Auto, pre);
    const Dir opposite = resolved.used == Dir::ToTibetan ? Dir::ToWylie : Dir::ToTibetan;
    auto other = ttime_convert_logic::Convert(text, opposite, pre);

    std::vector<std::wstring> items = {resolved.text, other.text};
    std::vector<int> dirs = {static_cast<int>(resolved.used), static_cast<int>(opposite)};

    *ppCandList =
        new (std::nothrow) CandidateList(service_, pRange, std::move(items), std::move(dirs));
    return *ppCandList ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP ConvertFnReconversion::Reconvert(ITfRange *pRange) {
    if (!pRange) return E_INVALIDARG;
    return service_->ApplyConvertToRange(pRange,
                                         static_cast<int>(ttime_convert_logic::Direction::Auto));
}

HRESULT CreateConvertFnReconversion(TextService *service, ITfFnReconversion **out) {
    if (!out) return E_INVALIDARG;
    *out = new (std::nothrow) ConvertFnReconversion(service);
    return *out ? S_OK : E_OUTOFMEMORY;
}
