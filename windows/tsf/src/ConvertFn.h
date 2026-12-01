#pragma once

#include <msctf.h>
#include <ctffunc.h>

#include <string>

class TextService;

// ITfFnReconversion for apps that offer reconversion (Word context menu, etc.).
class ConvertFnReconversion : public ITfFnReconversion {
public:
    explicit ConvertFnReconversion(TextService *service);
    ~ConvertFnReconversion();

    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfFunction
    STDMETHODIMP GetDisplayName(BSTR *pbstrName) override;

    // ITfFnReconversion
    STDMETHODIMP QueryRange(ITfRange *pRange, ITfRange **ppNewRange, BOOL *pfConvertable) override;
    STDMETHODIMP GetReconversion(ITfRange *pRange, ITfCandidateList **ppCandList) override;
    STDMETHODIMP Reconvert(ITfRange *pRange) override;

private:
    TextService *service_;
    LONG ref_ = 1;
};

HRESULT CreateConvertFnReconversion(TextService *service, ITfFnReconversion **out);
