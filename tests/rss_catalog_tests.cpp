// SPDX-License-Identifier: LGPL-3.0-only
#include "rss_catalog.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: "<<#x<<" at "<<__LINE__<<"\n";return 1;}}while(false)
int main(){
    using namespace darkelf::rss;
    const QUrl base("https://example.org/feed.xml");
    auto r=parse(R"(<rss version="2.0" xmlns:torrent="urn:test"><channel><title>Fixture</title>
      <item><title>Open Linux image</title><link>https://example.org/info</link><enclosure url="/files/download" type="application/x-bittorrent" length="1234"/></item>
      <item><title>Article only</title><description><![CDATA[<p>Summary text</p>]]></description><pubDate>Sun, 01 Jan 2023 12:00:00 GMT</pubDate><link>https://example.org/article</link></item>
      <item><title>Magnet</title><torrent:magnetURI>magnet:?xt=urn:btih:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa</torrent:magnetURI></item>
      <item><title>Unsafe</title><link>file:///etc/passwd</link></item>
    </channel></rss>)",base);
    CHECK(r.error.isEmpty());CHECK(r.items.size()==3);CHECK(r.title=="Fixture");
    CHECK(r.items[0].kind=="torrent");CHECK(r.items[0].link=="https://example.org/files/download");CHECK(r.items[0].bytes==1234);
    CHECK(r.items[1].kind=="rss-link");CHECK(r.items[1].summary.contains("Summary text"));CHECK(r.items[1].published.startsWith("Sun,"));CHECK(r.items[2].link.startsWith("magnet:"));
    auto atom=parse(R"(<feed xmlns="http://www.w3.org/2005/Atom"><title>Feed</title><entry><title>Open data</title>
      <link rel="alternate" href="https://example.org/news"/><link rel="enclosure" href="https://example.org/file.torrent"/>
    </entry></feed>)",base);
    CHECK(atom.error.isEmpty());CHECK(atom.items.size()==1);CHECK(atom.items[0].kind=="torrent");
    CHECK(!parse("<html><title>Error</title></html>",base).error.isEmpty());
    CHECK(!parse("<!DOCTYPE rss [<!ENTITY xx 'unsafe'>]><rss/>",base).error.isEmpty());
    CHECK(!parse("<rss><channel><item>",base).error.isEmpty());
    std::cout<<"RSS catalogue fixtures passed\n";
}
