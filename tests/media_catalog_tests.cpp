// SPDX-License-Identifier: LGPL-3.0-only
#include "media_catalog.hpp"
#include <QJsonDocument>
#include <iostream>
using namespace darkelf::media;
static QJsonObject object(const char *json){return QJsonDocument::fromJson(json).object();}
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: "<<#x<<" at "<<__LINE__<<"\n";return 1;}}while(false)
int main(){
    auto g=gutenberg(object(R"({"next":"https://gutendex.com/books/?page=2","results":[
      {"id":123,"copyright":false,"title":"Fixture book","authors":[{"name":"Author"}],"formats":{"application/epub+zip":"https://www.gutenberg.org/ebooks/123.epub3.images","text/plain":"https://www.gutenberg.org/files/123/123.txt"}},
      {"id":124,"copyright":true,"title":"Restricted","formats":{"application/epub+zip":"https://www.gutenberg.org/ebooks/124.epub"}},
      {"id":125,"title":"Unknown","formats":{"application/epub+zip":"https://www.gutenberg.org/ebooks/125.epub"}},
      {"id":126,"copyright":false,"title":"Wrong host","formats":{"application/epub+zip":"https://evil.example/126.epub"}}
    ]})"));
    CHECK(g.rows.size()==2);CHECK(!g.next.isEmpty());CHECK(g.rows[0].action=="download");
    auto a=archiveItems(object(R"({"response":{"numFound":100,"docs":[
      {"identifier":"comic-1","title":"Fixture comic","licenseurl":"https://creativecommons.org/publicdomain/mark/1.0/"},
      {"identifier":"comic-2","title":"Unknown rights"},
      {"identifier":"bad/path","title":"Invalid identifier","licenseurl":"https://creativecommons.org/publicdomain/zero/1.0/"}
    ]}})"),1);
    CHECK(a.rows.size()==1);CHECK(a.next=="2");CHECK(a.rows[0].action=="archive");
    auto f=archiveFiles(object(R"({"metadata":{"identifier":"comic-1","licenseurl":"https://creativecommons.org/publicdomain/mark/1.0/"},"files":[
      {"name":"Issue 1.cbz"},{"name":"Issue 1.pdf","private":"true"},{"name":"../escape.pdf"},{"name":"ignore.mp3"}
    ]})"),"comic-1");
    CHECK(f.rows.size()==1);CHECK(f.rows[0].filename=="Issue 1.cbz");CHECK(f.rows[0].url.toEncoded().contains("Issue%201.cbz"));
    CHECK(archiveFiles(object(R"({"metadata":{"identifier":"comic-1","licenseurl":"https://creativecommons.org/publicdomain/mark/1.0/","access-restricted-item":"true"},"files":[{"name":"restricted.pdf"}]})"),"comic-1").rows.isEmpty());
    auto c=commons(object(R"({"continue":{"gsroffset":15,"continue":"-||"},"query":{"pages":[{"title":"File:Fixture.webm","imageinfo":[{"url":"https://upload.wikimedia.org/wikipedia/commons/a/ab/Fixture.webm","descriptionurl":"https://commons.wikimedia.org/wiki/File:Fixture.webm","mime":"video/webm","extmetadata":{"LicenseUrl":{"value":"https://creativecommons.org/publicdomain/zero/1.0/"}}}]}]}})"),true);
    CHECK(c.rows.size()==1);CHECK(c.rows[0].format=="WEBM");CHECK(!c.next.isEmpty());
    CHECK(commons(object(R"({"query":{"pages":[{"title":"File:Unlicensed.pdf","imageinfo":[{"url":"https://upload.wikimedia.org/wiki/Unlicensed.pdf","descriptionurl":"https://commons.wikimedia.org/wiki/File:Unlicensed.pdf","mime":"application/pdf"}]}]}})"),false).rows.isEmpty());
    auto y=youtube(object(R"({"nextPageToken":"token","items":[{"id":{"videoId":"abcdefghijk"},"snippet":{"title":"Fixture &amp; test","channelTitle":"Example"}},{"id":{"videoId":"../bad"},"snippet":{"title":"Invalid"}}]})"));
    CHECK(y.rows.size()==1);CHECK(y.rows[0].action=="view");CHECK(y.rows[0].filename.isEmpty());CHECK(y.rows[0].title=="Fixture & test");
    CHECK(queryUrl("https://example.com",{{"q","A+B & C"}}).toEncoded().contains("A%2BB%20%26%20C"));
    CHECK(publicRights("https://example.com/publicdomain/zero/1.0/").isEmpty());
    CHECK(archiveTorrentQuery("silent film","movies").toEncoded().contains("mediatype%3Amovies"));
    CHECK(archiveTorrentQuery("!!!","music").isEmpty());
    CHECK(!archiveTorrentQuery("*","music").isEmpty());
    const auto torrentFixture=object(R"({"metadata":{"identifier":"fixture-1","licenseurl":"https://creativecommons.org/publicdomain/zero/1.0/"},"files":[{"name":"fixture-1_archive.torrent","format":"Archive BitTorrent"}]})");
    CHECK(archiveTorrentFile(torrentFixture,"fixture-1").toString()=="https://archive.org/download/fixture-1/fixture-1_archive.torrent");
    CHECK(archiveTorrentFile(torrentFixture,"other").isEmpty());
    CHECK(archiveTorrentFile(object(R"({"metadata":{"identifier":"fixture-1"},"files":[{"name":"fixture-1_archive.torrent","format":"Archive BitTorrent"}]})"),"fixture-1").isEmpty());
    CHECK(archiveTorrentFile(object(R"({"metadata":{"identifier":"fixture-1","licenseurl":"https://creativecommons.org/publicdomain/zero/1.0/","access-restricted-item":true},"files":[{"name":"fixture-1_archive.torrent","format":"Archive BitTorrent"}]})"),"fixture-1").isEmpty());
    CHECK(archiveTorrentFile(object(R"({"metadata":{"identifier":"fixture-1","licenseurl":"https://creativecommons.org/publicdomain/zero/1.0/"},"files":[{"name":"fixture-1_archive.torrent","format":"Archive BitTorrent","private":true}]})"),"fixture-1").isEmpty());
    std::cout<<"Media catalogue fixtures passed\n";
}
