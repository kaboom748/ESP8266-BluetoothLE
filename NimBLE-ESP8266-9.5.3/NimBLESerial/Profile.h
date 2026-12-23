// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>

namespace v7 { namespace profile {
// Fixed-size, versioned USB/flash layout. No pointer or host-endian integer
// appears in the image. Short UUIDs are little endian with 14 zero bytes.
constexpr unsigned MaxServices=6, MaxChars=12;
struct Service { uint8_t uuid[16]; char label[24]; };
struct Item {
 uint8_t uuid[16], service, id, props, type, len, bytes[20];
 char label[20], unit[6];
};
struct Profile {
 uint8_t version, ns, nc;
 char name[9];
 Service services[MaxServices];
 Item items[MaxChars];
};
static_assert(sizeof(Profile)==1056 && sizeof(Item)==67,"Unexpected wire layout");
// Version 1 profiles keep the same binary layout. Bits 1..6 optionally
// mark secondary services, each included by its preceding primary.
constexpr bool secondary(const Profile& p,unsigned i){
 return (p.version & (2u << i)) != 0;
}
alignas(4) static Profile active;
enum Type : uint8_t { Bool=1, U8, U16, I16, Float, Text, Hex, Temperature, Humidity };
static bool utf8(const uint8_t *v,unsigned n){
 for(unsigned i=0;i<n;){
  unsigned c=v[i++];
  if(c<32 || c==127)return false;
  if(c<128)continue;
  if(c<194||c>244)return false;
  unsigned count=c<224?1:c<240?2:3;
  if(i+count>n)return false;
  if((c==224&&v[i]<160)||(c==237&&v[i]>=160)||(c==240&&v[i]<144)||(c==244&&v[i]>=144))return false;
  while(count--)if((v[i++]&192)!=128)return false;
 }
 return true;
}
static bool validValue(const Item& c,const uint8_t* v,unsigned n){
 if(!v||!n||n>20)return false;
 const bool percent=c.unit[0]=='%'&&!c.unit[1];
 const unsigned u=n==2?v[0]+256u*v[1]:0;
 switch(c.type){
 case Bool:return n==1&&*v<2;
 case U8:return n==1&&(!percent||v[0]<=100);
 case U16:case I16:return n==2&&(!percent||u<=100);
 case Float:{
  if(n!=4||((v[3]&127)==127&&(v[2]&128)))return false;
  float f;memcpy(&f,v,4);return !percent||(f>=0&&f<=100);
 }
 case Text:return utf8(v,n);
 case Hex:return true;
 case Temperature:return n==2&&int16_t(u)>=-27315;
 case Humidity:return n==2&&u<=10000;
 default:return false;
 }
}
static unsigned shortId(const uint8_t* v){
 for(unsigned k=2;k<16;++k)if(v[k])return 0;
 return v[0]+256u*v[1];
}
static bool custom(const uint8_t* v){
 bool longId=false;
 for(unsigned i=2;i<16;++i)longId|=v[i]!=0;
 if(!longId)return false;
 const uint8_t base[12]={0xfb,0x34,0x9b,0x5f,0x80,0,0,0x80,0,0x10,0,0};
 return v[14]||v[15]||memcmp(v,base,12);
}
static bool labelOk(const char *s,unsigned max,bool allowEmpty=false){
 unsigned n=0;while(n<max&&s[n])++n;
 for(unsigned i=n;i<max;++i)if(s[i])return false;
 return (n||allowEmpty)&&utf8((const uint8_t*)s,n);
}
static bool validate(const Profile &p){
 if(p.ns<1||p.ns>MaxServices||p.nc<p.ns||p.nc>MaxChars||
    (p.version&3u)!=1u||(unsigned(p.version)>>(p.ns+1))||
    p.name[8]||!labelOk(p.name,9)||p.name[0]==' ')return false;
 for(unsigned i=0;p.name[i];++i)if(uint8_t(p.name[i])>126)return false;
 unsigned first=0;
 for(unsigned k=0;k<p.ns;++k){
  const Service &s=p.services[k];
  if(!labelOk(s.label,24))return false;
  for(unsigned j=0;j<k;++j)if(!memcmp(s.uuid,p.services[j].uuid,16))return false;
  const unsigned sig=shortId(s.uuid);
  // A standard primary must not acquire arbitrary Include attributes.
  if(secondary(p,k)&&(!custom(s.uuid)||!custom(p.services[k-1].uuid)))return false;
  unsigned required=0;
  if(sig==0x180a)required=3;
  else if(sig==0x180f)required=1;
  else if(sig==0x181a)required=2;
  else if(!custom(s.uuid))return false;
  unsigned i=first;
  for(;i<p.nc&&p.items[i].service==k;++i){
   const Item &c=p.items[i];
   if(!c.id||c.id>99||!labelOk(c.label,20)||!labelOk(c.unit,6,true)||!validValue(c,c.bytes,c.len))return false;
   if(!c.props||(c.props&~0x3e)||((c.props&12)&&(c.props&12)!=12))return false;
   for(unsigned j=0;j<p.ns;++j)if(!memcmp(c.uuid,p.services[j].uuid,16))return false;
   for(unsigned j=0;j<i;++j)if(c.id==p.items[j].id||!memcmp(c.uuid,p.items[j].uuid,16))return false;
   unsigned h=shortId(c.uuid),a=i-first;
   if(sig==0x180a){
    if(h!=(a==0?0x2a29:a==1?0x2a24:0x2a26)||c.type!=Text||c.props!=2||c.unit[0])return false;
   }else if(sig==0x180f){
    if(h!=0x2a19||c.type!=U8||c.props!=18||c.bytes[0]>100||c.unit[0]!='%'||c.unit[1])return false;
   }else if(sig==0x181a){
    if(h!=0x2a6e + a||c.type!=(a?Humidity:Temperature)||c.props!=18)return false;
    if(a?(c.unit[0]!='%'||c.unit[1]):(memcmp(c.unit,"\xc2\xb0" "C",4)!=0))return false;
   }else if(!custom(c.uuid))return false;
  }
  if(i==first||(required&&i-first!=required))return false;
  first=i;
 }
 return first==p.nc;
}
} }
