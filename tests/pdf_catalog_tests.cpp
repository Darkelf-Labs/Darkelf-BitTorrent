// SPDX-License-Identifier: LGPL-3.0-only
#include "pdf_catalog.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: "<<#x<<" at "<<__LINE__<<"\n";return 1;}}while(false)
int main(){
    using namespace darkelf::pdf;
    QString error;
    auto a=arxiv(R"(<feed xmlns="http://www.w3.org/2005/Atom" xmlns:opensearch="http://a9.com/-/spec/opensearch/1.1/">
      <opensearch:totalResults>3</opensearch:totalResults>
      <entry><id>http://arxiv.org/abs/2501.12345v1</id><title>Fixture / paper</title><author><name>A. Researcher</name></author><link title="pdf" type="application/pdf" href="http://arxiv.org/pdf/2501.12345v1"/></entry>
      <entry><id>https://arxiv.org/abs/1234.1234</id><title>Bad URL</title><link title="pdf" href="https://attacker.invalid/pdf/file"/></entry>
    </feed>)",0,&error);
    CHECK(error.isEmpty());CHECK(a.rows.size()==1);CHECK(a.next=="2");
    CHECK(a.rows[0].filename=="Fixture _ paper.pdf");CHECK(a.rows[0].url.scheme()=="https");
    CHECK(arxiv("<html/>",0,&error).rows.isEmpty()&&!error.isEmpty());
    auto e=europe(QJsonDocument::fromJson(R"({"nextCursorMark":"next","resultList":{"result":[
      {"pmcid":"PMC123","title":"Fixture open paper","isOpenAccess":"Y","fullTextUrlList":{"fullTextUrl":[{"documentStyle":"pdf","availabilityCode":"OA","url":"https://europepmc.org/articles/PMC123?pdf=render"}]}},
      {"pmcid":"PMC124","title":"Restricted","isOpenAccess":"N","fullTextUrlList":{"fullTextUrl":[{"documentStyle":"pdf","availabilityCode":"OA","url":"https://example.org/no.pdf"}]}},
      {"pmcid":"PMC125","title":"Non PDF","isOpenAccess":"Y","fullTextUrlList":{"fullTextUrl":[{"documentStyle":"html","availabilityCode":"OA","url":"https://example.org/no.html"}]}}
    ]}})").object(),"*");
    CHECK(e.rows.size()==1);CHECK(e.next=="next");
    const auto cc=QJsonDocument::fromJson(R"({"query":{"pages":[{"title":"File:Open manual.pdf","imageinfo":[{"url":"https://upload.wikimedia.org/wikipedia/commons/a/ab/Open_manual.pdf","descriptionurl":"https://commons.wikimedia.org/wiki/File:Open_manual.pdf","mime":"application/pdf","extmetadata":{"LicenseUrl":{"value":"https://creativecommons.org/licenses/by-sa/4.0/"}}}]}]}})").object();
    CHECK(commons(cc,false,true).rows.size()==1);
    CHECK(commons(cc,false,false).rows.isEmpty());
    CHECK(pdfName("../../unsafe")=="_.._unsafe.pdf");
    CHECK(signature("%PDF-1.5"));CHECK(!signature("<html>"));
    std::cout<<"PDF catalogue fixtures passed\n";
}
