#pragma once
#include "macos-platform.hpp"
#include <libxml/xmlreader.h>

// The DSN and FAA parsers both pull a few elements from bounded XML feeds.
// Keep their validation, including the Windows depth limits and DTD ban.
using HRESULT=int;
using XmlNodeType=int;
constexpr int S_OK=0,S_FALSE=1;
constexpr int XmlNodeType_CDATA=XML_READER_TYPE_CDATA;
constexpr int XmlNodeType_Text=XML_READER_TYPE_TEXT, XmlNodeType_Element=XML_READER_TYPE_ELEMENT,
              XmlNodeType_EndElement=XML_READER_TYPE_END_ELEMENT;
constexpr bool FAILED(int r){return r<0;}
class IXmlReader {
    xmlTextReaderPtr reader;
    int limit;
    std::wstring name,value;
    int copy(const xmlChar* src,std::wstring& buffer,const wchar_t** dst,UINT* size){
        if(!src)return -1;
        buffer=mac::wide(reinterpret_cast<const char*>(src));
        *dst=buffer.c_str();
        if(size)*size=UINT(buffer.size());
        return S_OK;
    }
public:
    IXmlReader(const std::string& xml,int maxDepth):
        reader(xmlReaderForMemory(xml.data(),int(xml.size()),nullptr,nullptr,
            XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING)),limit(maxDepth){}
    ~IXmlReader(){if(reader)xmlFreeTextReader(reader);}
    int Read(int* type){
        if(!reader)return -1;
        int status=xmlTextReaderRead(reader);
        if(status!=1)return status==0?S_FALSE:-1;
        *type=xmlTextReaderNodeType(reader);
        if(*type==XML_READER_TYPE_DOCUMENT_TYPE || xmlTextReaderDepth(reader)>limit)return -1;
        return S_OK;
    }
    int GetDepth(UINT* depth){*depth=xmlTextReaderDepth(reader);return S_OK;}
    bool IsEmptyElement(){return xmlTextReaderIsEmptyElement(reader)==1;}
    int GetQualifiedName(const wchar_t** s,UINT* n){return copy(xmlTextReaderConstName(reader),name,s,n);}
    int GetLocalName(const wchar_t** s,UINT* n){return copy(xmlTextReaderConstLocalName(reader),name,s,n);}
    int GetValue(const wchar_t** s,UINT* n){return copy(xmlTextReaderConstValue(reader),value,s,n);}
    int MoveToAttributeByName(const wchar_t* key,void*){
        return xmlTextReaderMoveToAttribute(reader,BAD_CAST mac::utf8(key).c_str())==1?S_OK:S_FALSE;
    }
    void MoveToElement(){xmlTextReaderMoveToElement(reader);}
};
