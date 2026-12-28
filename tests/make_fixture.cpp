// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// 重新生成带原生日期、时间和共享字符串的样例，只写到 build 目录。
#include <windows.h>
#include <urlmon.h>
#include <initguid.h>
#include <msopc.h>
#include <wrl/client.h>
#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
using namespace std;
using Microsoft::WRL::ComPtr;
void check(HRESULT hr) { if(FAILED(hr)){ cerr<<hex<<hr<<endl;exit(1); } }
int main(){
 filesystem::create_directories(L"build");
 check(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
 ComPtr<IOpcFactory> f;check(CoCreateInstance(CLSID_OpcFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IOpcFactory,(void**)f.GetAddressOf()));
 ComPtr<IOpcPackage> p;check(f->CreatePackage(&p));
 ComPtr<IOpcPartSet> parts; check(p->GetPartSet(&parts));
 auto part=[&](wstring name,wstring type,string content) {
    ComPtr<IOpcPartUri> u; check(f->CreatePartUri(name.c_str(),&u));
    ComPtr<IOpcPart> obj; check(parts->CreatePart(u.Get(),type.c_str(),OPC_COMPRESSION_NORMAL,&obj));
    ComPtr<IStream> s;check(obj->GetContentStream(&s));ULONG count=0;
    check(s->Write(content.data(),ULONG(content.size()),&count));
    return obj;
 };
 auto link=[](auto& parent,wstring target,wstring type,wstring id){
    ComPtr<IOpcRelationshipSet> set;check(parent->GetRelationshipSet(&set));
    ComPtr<IUri> uri;check(CreateUri(target.c_str(),Uri_CREATE_ALLOW_RELATIVE,0,&uri));
    ComPtr<IOpcRelationship> rel;
    check(set->CreateRelationship(id.c_str(),(L"http://schemas.openxmlformats.org/officeDocument/2006/relationships/"+type).c_str(),uri.Get(),OPC_URI_TARGET_MODE_INTERNAL,&rel));
 };
 string start=R"( xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main")";
 wstring base=L"application/vnd.openxmlformats-officedocument.spreadsheetml.";
 auto book=part(L"/xl/workbook.xml",base+L"sheet.main+xml","<workbook"+start+R"( xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets><sheet name="日程" sheetId="1" r:id="rId1"/></sheets></workbook>)");
 link(p,L"xl/workbook.xml",L"officeDocument",L"rId1");
 link(book,L"worksheets/sheet1.xml",L"worksheet",L"rId1");
 string labels="<sst"+start+R"( count="12" uniqueCount="12">)";
 for(string t:{"类型","名称","日期","开始","结束","地点","预计分钟","重复周数","标星","允许分段","编号","结束日期"}) labels+="<si><t>"+t+"</t></si>";
 part(L"/xl/sharedStrings.xml",base+L"sharedStrings+xml",labels+"</sst>");
 link(book,L"sharedStrings.xml",L"sharedStrings",L"rId2");
 part(L"/xl/styles.xml",base+L"styles+xml","<styleSheet"+start+R"(><fonts count="2"><font><sz val="11"/><name val="Microsoft YaHei"/></font><font><b/><sz val="11"/><color rgb="FFFFFFFF"/><name val="Microsoft YaHei"/></font></fonts><fills count="3"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill><fill><patternFill patternType="solid"><fgColor rgb="FF087565"/><bgColor indexed="64"/></patternFill></fill></fills><borders count="1"><border/></borders><cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs><cellXfs count="4"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/><xf numFmtId="14" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/><xf numFmtId="20" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/><xf numFmtId="0" fontId="1" fillId="2" borderId="0" xfId="0" applyFill="1" applyFont="1"/></cellXfs><cellStyles count="1"><cellStyle name="Normal" xfId="0" builtinId="0"/></cellStyles></styleSheet>)");
 link(book,L"styles.xml",L"styles",L"rId3");
 string sheet="<worksheet"+start+R"(><cols><col min="1" max="1" width="12" customWidth="1"/><col min="2" max="2" width="24" customWidth="1"/><col min="3" max="12" width="16" customWidth="1"/></cols><sheetData><row r="1" ht="24" customHeight="1">)";
 for(int n=0;n<12;++n) sheet+="<c r=\""+string(1,char('A'+n))+"1\" t=\"s\" s=\"3\"><v>"+to_string(n)+"</v></c>";
 sheet+=R"(</row><row r="2" ht="22" customHeight="1"><c r="A2" t="inlineStr"><is><t>考试</t></is></c><c r="B2" t="inlineStr"><is><t>数字电路考试</t></is></c><c r="C2" s="1"><v>46399</v></c><c r="D2" s="2"><v>0.375</v></c><c r="E2" s="2"><v>0.45833333333333</v></c><c r="F2" t="inlineStr"><is><t>教学楼 205</t></is></c><c r="H2"><v>1</v></c><c r="K2" t="inlineStr"><is><t>E101</t></is></c></row></sheetData></worksheet>)";
 part(L"/xl/worksheets/sheet1.xml",base+L"worksheet+xml",sheet);
 ComPtr<IStream> file; check(f->CreateStreamOnFile(filesystem::absolute(L"build/week.xlsx").c_str(),OPC_STREAM_IO_WRITE,nullptr,FILE_ATTRIBUTE_NORMAL,&file));
 check(f->WritePackageToStream(p.Get(),OPC_WRITE_DEFAULT,file.Get()));
 cout<<"[PASS] build/week.xlsx\n";
}
