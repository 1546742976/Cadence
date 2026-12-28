// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "import.hpp"
#include <windows.h>
#include <urlmon.h>
#include <initguid.h>
#include <msopc.h>
#include <xmllite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <fstream>

namespace planner {
using std::wstring;
using Microsoft::WRL::ComPtr;
namespace {
void require(HRESULT r) {
    if(FAILED(r)) throw r;
}
struct ComContext {
    HRESULT status=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ~ComContext() { if(SUCCEEDED(status)) CoUninitialize(); }
};

// 用 Windows 自带 OPC 和 XmlLite 只读工作表，不执行公式或宏。
class Package {
    ComPtr<IOpcFactory> factory;
    ComPtr<IStream> file;
    ComPtr<IOpcPackage> package;
    ComPtr<IOpcPartSet> parts;
public:
    explicit Package(const std::filesystem::path& path) {
        require(CoCreateInstance(CLSID_OpcFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IOpcFactory,
                                  reinterpret_cast<void**>(factory.GetAddressOf())));
        require(factory->CreateStreamOnFile(std::filesystem::absolute(path).c_str(),
                 OPC_STREAM_IO_READ,nullptr,FILE_ATTRIBUTE_NORMAL,&file));
        require(factory->ReadPackageFromStream(file.Get(),OPC_READ_DEFAULT,&package));
        require(package->GetPartSet(&parts));
    }
    template<class F> bool scan(const wchar_t* name, F visit) {
        ComPtr<IOpcPartUri> uri;
        require(factory->CreatePartUri(name,&uri));
        BOOL exists=FALSE;
        require(parts->PartExists(uri.Get(),&exists));
        if(!exists) return false;
        ComPtr<IOpcPart> part;
        require(parts->GetPart(uri.Get(),&part));
        ComPtr<IStream> stream;
        require(part->GetContentStream(&stream));
        STATSTG info{};
        require(stream->Stat(&info,STATFLAG_NONAME));
        if(info.cbSize.QuadPart>16*1024*1024) throw E_INVALIDARG;
        ComPtr<IXmlReader> xml;
        require(CreateXmlReader(IID_IXmlReader,reinterpret_cast<void**>(xml.GetAddressOf()),nullptr));
        require(xml->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit));
        require(xml->SetInput(stream.Get()));
        XmlNodeType type;
        HRESULT result;
        while((result=xml->Read(&type))==S_OK) {
            const wchar_t* raw=nullptr;
            if(type==XmlNodeType_Element || type==XmlNodeType_EndElement)
                require(xml->GetLocalName(&raw,nullptr));
            else if(type==XmlNodeType_Text || type==XmlNodeType_CDATA) require(xml->GetValue(&raw,nullptr));
            else continue;
            wstring value=raw?raw:L"";
            bool empty=type==XmlNodeType_Element && xml->IsEmptyElement();
            visit(xml.Get(),type,value);
            if(empty) visit(xml.Get(),XmlNodeType_EndElement,value);
        }
        require(result);
        return true;
    }
};

wstring attribute(IXmlReader* node,const wchar_t* name) {
    if(node->MoveToAttributeByName(name,nullptr)!=S_OK) return {};
    const wchar_t* text=nullptr;
    require(node->GetValue(&text,nullptr));
    wstring value=text?text:L"";
    node->MoveToElement();
    return value;
}

Row readStrings(Package& p) {
    Row strings;
    bool inText=false;
    p.scan(L"/xl/sharedStrings.xml",[&](IXmlReader*,XmlNodeType type,const wstring& s) {
        if(type==XmlNodeType_Element && s==L"si") strings.emplace_back();
        if(type==XmlNodeType_Element && s==L"t") inText=true;
        if(type==XmlNodeType_EndElement && s==L"t") inText=false;
        if(inText && !strings.empty() && (type==XmlNodeType_Text || type==XmlNodeType_CDATA))
            strings.back()+=s;
    });
    return strings;
}

wstring cellText(wstring value,const wstring& type,const wstring& heading,const Row& strings,bool use1904) {
    if(value.empty()) return {};
    if(type==L"s") {
        if(value.find_first_not_of(L"0123456789")!=wstring::npos) throw E_INVALIDARG;
        return strings.at(std::stoul(value));
    }
    if(type==L"d" && value.size()>=10) return value.substr(0,10);
    if(!type.empty() && type!=L"n") return value;
    wchar_t* end=nullptr;
    double number=std::wcstod(value.c_str(),&end);
    if(*end || !std::isfinite(number)) return value;
    if((heading==L"日期" || heading==L"结束日期") && number>=1 && number<110000) {
        // 1900 日期系统下 1970-01-01 的序号为 25569。
        return dayText((Minute(number)-(use1904?24107:25569))*Day);
    }
    if((heading==L"开始" || heading==L"结束") && number>=0 && number<1)
        return clockText(std::lround(number*Day));
    return value;
}
} // namespace

Batch readXlsx(const std::filesystem::path& path) {
    ComContext com;
    try {
        Package p(path);
        bool use1904=false;
        p.scan(L"/xl/workbook.xml",[&](IXmlReader* node,XmlNodeType type,const wstring& s) {
            if(type==XmlNodeType_Element && s==L"workbookPr") {
                auto a=attribute(node,L"date1904"); use1904=a==L"1" || a==L"true";
            }
        });
        auto strings=readStrings(p);
        Table rows;
        Row row;
        wstring type,value;
        int col=0;
        bool reading=false;
        bool found=p.scan(L"/xl/worksheets/sheet1.xml",[&](IXmlReader* node,XmlNodeType t,const wstring& s) {
            if(t==XmlNodeType_Element) {
                if(s==L"row") {row.clear();col=0;}
                if(s==L"c") {
                    value.clear();type=attribute(node,L"t");
                    auto address=attribute(node,L"r");
                    int n=0;
                    for(auto c:address) {
                        if(c<L'A' || c>L'Z') break;
                        n=n*26+int(c-L'A')+1;
                        if(n>16384) throw E_INVALIDARG;
                    }
                    if(n) col=n-1;
                }
                if(s==L"v" || s==L"t") reading=true;
            } else if(t==XmlNodeType_EndElement) {
                if(s==L"v" || s==L"t") reading=false;
                if(s==L"c") {
                    if(col<128) {
                        if(int(row.size())<=col) row.resize(col+1);
                        wstring head=!rows.empty() && int(rows[0].size())>col?rows[0][col]:L"";
                        row[col]=cellText(value,type,head,strings,use1904);
                    }
                    ++col;
                }
                if(s==L"row" && !row.empty()) {
                    if(rows.size()>10000) throw E_INVALIDARG;
                    rows.push_back(std::move(row));
                }
            } else if(reading) value+=s;
        });
        if(!found) return {{},{L"没有找到 sheet1 工作表。请用样例表的第一张工作表。"}};
        return readTable(rows,L"Excel");
    } catch (HRESULT) {
        return {{},{L"无法打开 Excel 工作表。请使用未加密、格式完整的 .xlsx 文件。"}};
    } catch(const std::exception&) {
        return {{},{L"Excel 表格内容无效。请按示例整理。"}};
    }
}

Batch readFile(const std::filesystem::path& path) {
    auto ext=path.extension().wstring();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return std::towlower(c);});
    if(ext==L".xlsx") return readXlsx(path);
    if(ext!=L".csv" && ext!=L".ics") return {{},{L"请选择 CSV、ICS 或 XLSX 文件。"}};
    std::ifstream f(path,std::ios::binary);
    if(!f) return {{},{L"无法读取所选文件。"}};
    std::string bytes((std::istreambuf_iterator<char>(f)),{});
    auto text=fromUTF8(bytes);
    if(text.empty()) return {{},{L"文件为空或编码无效。请另存为 UTF-8。"}};
    return ext==L".csv"?readCsv(text):readIcs(text);
}
} // namespace planner
