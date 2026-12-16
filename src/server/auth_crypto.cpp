#include "server/auth_crypto.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QUuid>
#include <stdexcept>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace palletizing {
QByteArray secureRandom(int bytes) {
    if(bytes<1 || bytes>4096) throw std::runtime_error("Invalid random size");
    QByteArray result(bytes,Qt::Uninitialized);
    if(RAND_bytes(reinterpret_cast<unsigned char*>(result.data()),bytes)!=1) throw std::runtime_error("Random generator failed");
    return result;
}
QByteArray passwordDigest(const QByteArray& password,const QByteArray& salt,int iterations) {
    if(iterations<1 || iterations>5000000 || password.size()>512 || salt.size()<16 || salt.size()>64)
        throw std::runtime_error("Invalid password derivation parameters");
    QByteArray result(32,Qt::Uninitialized);
    if(PKCS5_PBKDF2_HMAC(password.constData(),int(password.size()),reinterpret_cast<const unsigned char*>(salt.constData()),
                         int(salt.size()),iterations,EVP_sha256(),32,reinterpret_cast<unsigned char*>(result.data()))!=1)
        throw std::runtime_error("Password derivation failed");
    return result;
}
QByteArray sha256(const QByteArray& value) { return QCryptographicHash::hash(value,QCryptographicHash::Sha256); }
QByteArray hmac256(const QByteArray& key,const QByteArray& value) {
    if(key.size()!=32) throw std::runtime_error("Authentication key unavailable");
    QByteArray out(32,Qt::Uninitialized);unsigned int size=0;
    if(!HMAC(EVP_sha256(),key.constData(),int(key.size()),reinterpret_cast<const unsigned char*>(value.constData()),
             std::size_t(value.size()),reinterpret_cast<unsigned char*>(out.data()),&size) || size!=32)
        throw std::runtime_error("Authentication digest failed");
    return out;
}
bool constantTimeEqual(const QByteArray& a,const QByteArray& b) {
    return a.size()==b.size() && !a.isEmpty() && CRYPTO_memcmp(a.constData(),b.constData(),std::size_t(a.size()))==0;
}
namespace {
bool validUtf8(const std::string& value,int min,int max,bool controls) {
    if(value.size()>512 || value.find('\0')!=std::string::npos) return false;
    QStringDecoder decode(QStringDecoder::Utf8);const QString text=decode(QByteArray::fromStdString(value));
    if(decode.hasError()) return false;
    const auto chars=text.toUcs4();if(chars.size()<min || chars.size()>max) return false;
    if(!controls) for(auto c:chars) if(c<32 || c==127) return false;
    return true;
}
#ifdef Q_OS_WIN
struct Handle { HANDLE h=INVALID_HANDLE_VALUE;~Handle(){if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);} };
struct LocalMemory { void* p=nullptr;~LocalMemory(){if(p) LocalFree(p);} };
QByteArray currentSid() {
    HANDLE token=nullptr;if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)) return {};
    DWORD size=0;GetTokenInformation(token,TokenUser,nullptr,0,&size);QByteArray buffer(int(size),Qt::Uninitialized);
    if(!GetTokenInformation(token,TokenUser,buffer.data(),size,&size)) {CloseHandle(token);return {};}
    CloseHandle(token);const auto sid=reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid;
    return QByteArray(reinterpret_cast<const char*>(sid),int(GetLengthSid(sid)));
}
bool privateHandle(HANDLE handle,const QByteArray& sid) {
    PSECURITY_DESCRIPTOR descriptor=nullptr;PSID owner=nullptr;PACL acl=nullptr;
    if(GetSecurityInfo(handle,SE_FILE_OBJECT,OWNER_SECURITY_INFORMATION|DACL_SECURITY_INFORMATION,&owner,nullptr,&acl,nullptr,&descriptor)!=ERROR_SUCCESS) return false;
    LocalMemory memory{descriptor};
    if(!owner || sid.isEmpty() || !EqualSid(owner,const_cast<char*>(sid.constData())) || !acl) return false;
    SECURITY_DESCRIPTOR_CONTROL control=0;DWORD revision=0;
    if(!GetSecurityDescriptorControl(descriptor,&control,&revision) || !(control&SE_DACL_PROTECTED)) return false;
    BYTE systemSid[SECURITY_MAX_SID_SIZE];DWORD length=sizeof(systemSid);
    if(!CreateWellKnownSid(WinLocalSystemSid,nullptr,systemSid,&length)) return false;
    for(DWORD i=0;i<acl->AceCount;++i) {
        void* raw=nullptr;if(!GetAce(acl,i,&raw)) return false;
        auto* header=static_cast<ACE_HEADER*>(raw);
        if(header->AceType==ACCESS_DENIED_ACE_TYPE) continue;
        if(header->AceType!=ACCESS_ALLOWED_ACE_TYPE) return false;
        auto* ace=static_cast<ACCESS_ALLOWED_ACE*>(raw);auto* allowed=&ace->SidStart;
        if(!EqualSid(allowed,const_cast<char*>(sid.constData())) && !EqualSid(allowed,systemSid)) return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    return GetFileInformationByHandle(handle,&info) && !(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY));
}
bool privateWrite(const QString& path,const QByteArray& value) {
    const auto sid=currentSid();if(sid.isEmpty()) return false;
    LPWSTR sidString=nullptr;if(!ConvertSidToStringSidW(const_cast<char*>(sid.constData()),&sidString)) return false;
    LocalMemory sidMemory{sidString};
    const auto sddl=QStringLiteral("O:%1D:P(A;;FA;;;SY)(A;;FA;;;%1)").arg(QString::fromWCharArray(sidString));
    PSECURITY_DESCRIPTOR descriptor=nullptr;
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(reinterpret_cast<LPCWSTR>(sddl.utf16()),SDDL_REVISION_1,&descriptor,nullptr)) return false;
    LocalMemory memory{descriptor};SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES),descriptor,FALSE};
    Handle file{CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),GENERIC_WRITE|READ_CONTROL|FILE_READ_ATTRIBUTES,0,&attributes,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr)};
    if(file.h==INVALID_HANDLE_VALUE || !privateHandle(file.h,sid)) return false;
    DWORD written=0;return WriteFile(file.h,value.constData(),DWORD(value.size()),&written,nullptr) && written==DWORD(value.size()) && FlushFileBuffers(file.h);
}
bool privateRead(const QString& path,QByteArray* out) {
    Handle file{CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),GENERIC_READ|READ_CONTROL,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    if(file.h==INVALID_HANDLE_VALUE || !privateHandle(file.h,currentSid())) return false;
    LARGE_INTEGER size{};if(!GetFileSizeEx(file.h,&size) || size.QuadPart<1 || size.QuadPart>16384) return false;
    out->resize(qsizetype(size.QuadPart));DWORD read=0;
    return ReadFile(file.h,out->data(),DWORD(out->size()),&read,nullptr) && read==DWORD(out->size());
}
#else
struct FileDescriptor {int fd;~FileDescriptor(){if(fd>=0) ::close(fd);} };
bool privateWrite(const QString& path,const QByteArray& value) {
    FileDescriptor file{::open(QFile::encodeName(path).constData(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600)};
    if(file.fd<0) return false;
    qsizetype done=0;
    while(done<value.size()) {const auto n=::write(file.fd,value.constData()+done,std::size_t(value.size()-done));if(n<=0)return false;done+=n;}
    return ::fsync(file.fd)==0;
}
bool privateRead(const QString& path,QByteArray* out) {
    FileDescriptor file{::open(QFile::encodeName(path).constData(),O_RDONLY|O_NOFOLLOW)};
    if(file.fd<0) return false;
    struct stat stat{};
    if(::fstat(file.fd,&stat)!=0 || !S_ISREG(stat.st_mode) || stat.st_uid!=::getuid() || (stat.st_mode&0777)!=0600 || stat.st_size<1 || stat.st_size>16384) return false;
    out->resize(stat.st_size);qsizetype done=0;
    while(done<out->size()) {const auto n=::read(file.fd,out->data()+done,std::size_t(out->size()-done));if(n<=0)return false;done+=n;}
    return true;
}
#endif
}
bool validPassword(const std::string& value) { return validUtf8(value,12,128,true); }
bool validUsername(const std::string& value) {
    if(value.size()<3 || value.size()>64) return false;
    for(const unsigned char c:value) if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-')) return false;
    return true;
}
bool validDisplayName(const std::string& value) { return validUtf8(value,1,128,false); }
bool AuthKeys::load(const QString& path,bool createIfMissing,QString* error) {
    active_.clear();keys_.clear();
    auto fail=[&]{if(error)*error="Authentication key file missing, invalid or not private";return false;};
    if(!QFileInfo::exists(path)) {
        if(!createIfMissing) return true;
        if(!QDir().mkpath(QFileInfo(path).absolutePath())) return fail();
        const auto id="key-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QJsonObject object{{"format",1},{"active_key_id",id},{"keys",QJsonObject{{id,QString::fromLatin1(secureRandom(32).toHex())}}}};
        if(!privateWrite(path,QJsonDocument(object).toJson(QJsonDocument::Compact))) return fail();
    }
    QByteArray bytes;if(!privateRead(path,&bytes)) return fail();
    const auto document=QJsonDocument::fromJson(bytes);if(!document.isObject()) return fail();
    const auto object=document.object();if(object.size()!=3 || object["format"].toInt()!=1 || !object["keys"].isObject() || !object["active_key_id"].isString()) return fail();
    const auto entries=object["keys"].toObject();if(entries.isEmpty() || entries.size()>8) return fail();
    QMap<QString,QByteArray> keys;
    for(auto i=entries.begin();i!=entries.end();++i) {
        const auto text=i.value().toString();
        if(!QRegularExpression("^[A-Za-z0-9_.-]{1,64}$").match(i.key()).hasMatch() || !QRegularExpression("^[0-9a-f]{64}$").match(text).hasMatch()) return fail();
        keys[i.key()]=QByteArray::fromHex(text.toLatin1());
    }
    const auto active=object["active_key_id"].toString();if(!keys.contains(active)) return fail();
    keys_=std::move(keys);active_=active;return true;
}
QMap<QString,QByteArray> AuthKeys::fingerprints(const QByteArray& canonical) const {
    QMap<QString,QByteArray> result;for(auto i=keys_.begin();i!=keys_.end();++i)result[i.key()]=hmac256(i.value(),canonical);return result;
}
}
