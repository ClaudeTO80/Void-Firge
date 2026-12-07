#include <voidforge/json/codec.hpp>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace voidforge::json {
namespace {
using namespace data;

struct Value {
    using Array = std::vector<Value>;
    using Object = std::map<std::string, Value>;
    std::variant<std::nullptr_t, bool, double, std::uint64_t, std::int64_t, std::string, Array, Object> v{nullptr};
    Value() = default;
    Value(bool x) : v(x) {}
    Value(double x) : v(x) {}
    Value(std::uint64_t x) : v(x) {}
    Value(int x) : v(static_cast<std::int64_t>(x)) {}
    Value(const std::string& x) : v(x) {}
    Value(const char* x) : v(std::string(x)) {}
    Value(Array x) : v(std::move(x)) {}
    Value(Object x) : v(std::move(x)) {}
};

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ff) { out.push_back(static_cast<char>(0xc0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3f))); }
    else if (cp <= 0xffff) { out.push_back(static_cast<char>(0xe0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f))); out.push_back(static_cast<char>(0x80 | (cp & 0x3f))); }
    else { out.push_back(static_cast<char>(0xf0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f))); out.push_back(static_cast<char>(0x80 | (cp & 0x3f))); }
}

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}
    Value parse() { ws(); auto x = value(0); ws(); if (p_ != s_.size()) fail("trailing characters"); return x; }
private:
    const std::string& s_; std::size_t p_{0};
    [[noreturn]] void fail(const char* m) const { throw std::runtime_error(std::string(m) + " at byte " + std::to_string(p_)); }
    void ws() { while (p_ < s_.size() && (s_[p_]==' ' || s_[p_]=='\n' || s_[p_]=='\r' || s_[p_]=='\t')) ++p_; }
    bool take(char c) { ws(); if (p_ < s_.size() && s_[p_]==c) { ++p_; return true; } return false; }
    void expect(char c) { if (!take(c)) fail("unexpected token"); }
    std::uint32_t hex4() { std::uint32_t n=0; for(int i=0;i<4;++i) { if(p_>=s_.size()) fail("incomplete unicode escape"); char c=s_[p_++]; n <<= 4; if(c>='0'&&c<='9') n|=c-'0'; else if(c>='a'&&c<='f') n|=c-'a'+10; else if(c>='A'&&c<='F') n|=c-'A'+10; else fail("invalid unicode escape"); } return n; }
    std::string str() {
        expect('"'); std::string out;
        while(p_<s_.size()) { unsigned char c=static_cast<unsigned char>(s_[p_++]); if(c=='"') return out; if(c<0x20) fail("control character in string"); if(c!='\\') { out.push_back(static_cast<char>(c)); continue; }
            if(p_>=s_.size()) fail("incomplete escape");
            char e=s_[p_++];
            switch(e) { case '"': out.push_back('"'); break; case '\\': out.push_back('\\'); break; case '/': out.push_back('/'); break; case 'b': out.push_back('\b'); break; case 'f': out.push_back('\f'); break; case 'n': out.push_back('\n'); break; case 'r': out.push_back('\r'); break; case 't': out.push_back('\t'); break;
            case 'u': { auto cp=hex4(); if(cp>=0xd800 && cp<=0xdbff) { if(p_+2>s_.size() || s_[p_]!='\\' || s_[p_+1]!='u') fail("missing low surrogate"); p_+=2; auto lo=hex4(); if(lo<0xdc00 || lo>0xdfff) fail("invalid low surrogate"); cp=0x10000+((cp-0xd800)<<10)+(lo-0xdc00); } else if(cp>=0xdc00 && cp<=0xdfff) fail("unexpected low surrogate"); appendUtf8(out,cp); break; }
            default: fail("invalid escape"); }
        } fail("unterminated string");
    }
    Value number() { const auto start=p_; if(p_<s_.size()&&s_[p_]=='-') ++p_; if(p_>=s_.size()) fail("invalid number"); if(s_[p_]=='0') ++p_; else { if(!std::isdigit(static_cast<unsigned char>(s_[p_]))) fail("invalid number"); while(p_<s_.size()&&std::isdigit(static_cast<unsigned char>(s_[p_]))) ++p_; } if(p_<s_.size()&&s_[p_]=='.') { ++p_; auto q=p_; while(p_<s_.size()&&std::isdigit(static_cast<unsigned char>(s_[p_]))) ++p_; if(q==p_) fail("invalid fraction"); } if(p_<s_.size()&&(s_[p_]=='e'||s_[p_]=='E')) { ++p_; if(p_<s_.size()&&(s_[p_]=='+'||s_[p_]=='-')) ++p_; auto q=p_; while(p_<s_.size()&&std::isdigit(static_cast<unsigned char>(s_[p_]))) ++p_; if(q==p_) fail("invalid exponent"); } const auto token=s_.substr(start,p_-start); if(token.find_first_of(".eE")==std::string::npos) { try { if(!token.empty() && token[0]=='-') return Value(static_cast<double>(std::stoll(token))); return Value(static_cast<std::uint64_t>(std::stoull(token))); } catch(...) { fail("integer out of range"); } } double d=0; try { d=std::stod(token); } catch(...) { fail("number out of range"); } if(!std::isfinite(d)) fail("non-finite number"); return Value(d); }
    Value value(unsigned depth) { if(depth>128) fail("maximum nesting depth exceeded"); ws(); if(p_>=s_.size()) fail("unexpected end"); char c=s_[p_]; if(c=='"') return Value(str()); if(c=='-'||std::isdigit(static_cast<unsigned char>(c))) return number(); if(s_.compare(p_,4,"true")==0){p_+=4;return Value(true);} if(s_.compare(p_,5,"false")==0){p_+=5;return Value(false);} if(s_.compare(p_,4,"null")==0){p_+=4;return Value();}
        if(take('[')){ Value::Array a; if(take(']')) return Value(std::move(a)); do { a.push_back(value(depth+1)); } while(take(',')); expect(']'); return Value(std::move(a)); }
        if(take('{')){ Value::Object o; if(take('}')) return Value(std::move(o)); do { ws(); if(p_>=s_.size()||s_[p_]!='"') fail("object key must be a string"); auto k=str(); expect(':'); auto inserted=o.emplace(k,value(depth+1)); if(!inserted.second) fail("duplicate object key"); } while(take(',')); expect('}'); return Value(std::move(o)); }
        fail("invalid value"); }
};

void quote(std::ostringstream& o, const std::string& s) { o << '"'; for(unsigned char c:s) { switch(c) { case '"':o<<"\\\"";break; case '\\':o<<"\\\\";break; case '\b':o<<"\\b";break; case '\f':o<<"\\f";break; case '\n':o<<"\\n";break; case '\r':o<<"\\r";break; case '\t':o<<"\\t";break; default: if(c<0x20) o<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<static_cast<int>(c)<<std::dec; else o<<static_cast<char>(c); } } o << '"'; }
void dump(std::ostringstream& o,const Value& x) { if(std::holds_alternative<std::nullptr_t>(x.v))o<<"null"; else if(auto p=std::get_if<bool>(&x.v))o<<(*p?"true":"false"); else if(auto p=std::get_if<double>(&x.v)){ if(!std::isfinite(*p)) throw std::runtime_error("cannot encode non-finite number"); o<<std::setprecision(17)<<*p; } else if(auto p=std::get_if<std::uint64_t>(&x.v))o<<*p; else if(auto p=std::get_if<std::int64_t>(&x.v))o<<*p; else if(auto p=std::get_if<std::string>(&x.v))quote(o,*p); else if(auto p=std::get_if<Value::Array>(&x.v)){o<<'[';bool first=true;for(const auto&v:*p){if(!first)o<<',';first=false;dump(o,v);}o<<']';} else {o<<'{';bool first=true;for(const auto&kv:std::get<Value::Object>(x.v)){if(!first)o<<',';first=false;quote(o,kv.first);o<<':';dump(o,kv.second);}o<<'}';} }
std::string stringify(const Value& v){std::ostringstream o;dump(o,v);return o.str();}
const Value::Object& object(const Value& v){auto p=std::get_if<Value::Object>(&v.v);if(!p)throw std::runtime_error("expected object");return *p;}
const Value::Array& array(const Value& v){auto p=std::get_if<Value::Array>(&v.v);if(!p)throw std::runtime_error("expected array");return *p;}
const Value& field(const Value& v,const char* k){const auto&o=object(v);auto i=o.find(k);if(i==o.end())throw std::runtime_error(std::string("missing field: ")+k);return i->second;}
const Value* optionalField(const Value& v,const char* k){const auto&o=object(v);auto i=o.find(k);return i==o.end()?nullptr:&i->second;}
std::string text(const Value& v){auto p=std::get_if<std::string>(&v.v);if(!p)throw std::runtime_error("expected string");return *p;}
double real(const Value& v){if(auto p=std::get_if<double>(&v.v))return *p;if(auto p=std::get_if<std::uint64_t>(&v.v))return static_cast<double>(*p);if(auto p=std::get_if<std::int64_t>(&v.v))return static_cast<double>(*p);throw std::runtime_error("expected number");}
bool boolean(const Value& v){auto p=std::get_if<bool>(&v.v);if(!p)throw std::runtime_error("expected boolean");return *p;}
std::uint64_t uintv(const Value& v){if(auto p=std::get_if<std::uint64_t>(&v.v))return *p;if(auto p=std::get_if<std::int64_t>(&v.v)){if(*p<0)throw std::runtime_error("expected unsigned integer");return static_cast<std::uint64_t>(*p);}double d=real(v);if(d<0||d>=18446744073709551616.0||std::floor(d)!=d)throw std::runtime_error("expected unsigned integer");return static_cast<std::uint64_t>(d);}
int intv(const Value&v,int maximum,const char* name){double d=real(v);if(d<0||d>maximum||std::floor(d)!=d)throw std::runtime_error(std::string("invalid enum value: ")+name);return static_cast<int>(d);}
Value arr(const std::vector<Value>& v){return Value(Value::Array(v));}
Value obj(Value::Object v){return Value(std::move(v));}
Value vec(const Vec3&v){return obj({{"x",v.x},{"y",v.y},{"z",v.z}});}
Vec3 readVec(const Value&v){return {real(field(v,"x")),real(field(v,"y")),real(field(v,"z"))};}
Value version(const ContractVersion&v){return obj({{"major",static_cast<int>(v.major)},{"minor",static_cast<int>(v.minor)}});}
ContractVersion readVersion(const Value&v){auto a=uintv(field(v,"major")),b=uintv(field(v,"minor"));if(a>65535||b>65535)throw std::runtime_error("contract version out of range");return {static_cast<std::uint16_t>(a),static_cast<std::uint16_t>(b)};}
Value node(const Node&v){return obj({{"id",v.id},{"position",vec(v.position)}});} Node readNode(const Value&v){return {uintv(field(v,"id")),readVec(field(v,"position"))};}
Value element(const Element&v){Value::Array c;for(auto id:v.connectivity)c.emplace_back(id);return obj({{"id",v.id},{"topology",static_cast<int>(v.topology)},{"connectivity",Value(std::move(c))},{"physicalVolume",v.physicalVolume},{"regionId",v.regionId},{"materialId",v.materialId},{"role",static_cast<int>(v.role)}});}
Element readElement(const Value&v){Element x;x.id=uintv(field(v,"id"));x.topology=static_cast<ElementTopology>(intv(field(v,"topology"),15,"ElementTopology"));for(const auto&i:array(field(v,"connectivity")))x.connectivity.push_back(uintv(i));x.physicalVolume=real(field(v,"physicalVolume"));x.regionId=uintv(field(v,"regionId"));x.materialId=uintv(field(v,"materialId"));x.role=static_cast<ElementRole>(intv(field(v,"role"),3,"ElementRole"));return x;}
Value mesh(const MeshData&v){Value::Array ns,es;for(const auto&x:v.nodes)ns.push_back(node(x));for(const auto&x:v.elements)es.push_back(element(x));return obj({{"meshUid",v.meshUid},{"revision",v.revision},{"coordinates",static_cast<int>(v.coordinates)},{"lengthUnit",v.lengthUnit},{"volumeUnit",v.volumeUnit},{"nodes",Value(std::move(ns))},{"elements",Value(std::move(es))}});}
MeshData readMesh(const Value&v){MeshData x;x.meshUid=text(field(v,"meshUid"));x.revision=uintv(field(v,"revision"));x.coordinates=static_cast<CoordinateSystem>(intv(field(v,"coordinates"),0,"CoordinateSystem"));x.lengthUnit=text(field(v,"lengthUnit"));x.volumeUnit=text(field(v,"volumeUnit"));for(const auto&i:array(field(v,"nodes")))x.nodes.push_back(readNode(i));for(const auto&i:array(field(v,"elements")))x.elements.push_back(readElement(i));return x;}
Value material(const MaterialData&v){return obj({{"id",v.id},{"name",v.name},{"youngModulus",v.youngModulus},{"poissonRatio",v.poissonRatio},{"density",v.density}});} MaterialData readMaterial(const Value&v){return {uintv(field(v,"id")),text(field(v,"name")),real(field(v,"youngModulus")),real(field(v,"poissonRatio")),real(field(v,"density"))};}
Value region(const RegionData&v){return obj({{"id",v.id},{"name",v.name},{"role",static_cast<int>(v.role)}});} RegionData readRegion(const Value&v){return {uintv(field(v,"id")),text(field(v,"name")),static_cast<ElementRole>(intv(field(v,"role"),3,"ElementRole"))};}
Value response(const ResponseValue&v){return obj({{"kind",static_cast<int>(v.kind)},{"name",v.name},{"value",v.value},{"unit",v.unit}});} ResponseValue readResponse(const Value&v){return {static_cast<ResponseKind>(intv(field(v,"kind"),7,"ResponseKind")),text(field(v,"name")),real(field(v,"value")),text(field(v,"unit"))};}
Value constraint(const ConstraintValue&v){return obj({{"id",v.id},{"name",v.name},{"value",v.value},{"limit",v.limit},{"lowerBound",v.lowerBound}});} ConstraintValue readConstraint(const Value&v){return {uintv(field(v,"id")),text(field(v,"name")),real(field(v,"value")),real(field(v,"limit")),boolean(field(v,"lowerBound"))};}
Value sensitivity(const ElementSensitivity&v){return obj({{"elementId",v.elementId},{"dCompliance_dDensity",v.dCompliance_dDensity}});} ElementSensitivity readSensitivity(const Value&v){return {uintv(field(v,"elementId")),real(field(v,"dCompliance_dDensity"))};}
Value density(const DensityValue&v){return obj({{"elementId",v.elementId},{"density",v.density}});} DensityValue readDensity(const Value&v){return {uintv(field(v,"elementId")),real(field(v,"density"))};}
Value envelope(const char* type,Value payload){return obj({{"schema","voidforge-json"},{"schemaVersion",1},{"payloadType",type},{"payload",std::move(payload)}});}
const Value& payload(const Value&v,const char*type){if(text(field(v,"schema"))!="voidforge-json")throw std::runtime_error("unsupported JSON schema identifier");if(uintv(field(v,"schemaVersion"))!=1)throw std::runtime_error("unsupported JSON schema version");if(text(field(v,"payloadType"))!=type)throw std::runtime_error("JSON payload type mismatch");return field(v,"payload");}
Value problemValue(const OptimizationProblem&v){Value::Array ms,rs;for(const auto&x:v.materials)ms.push_back(material(x));for(const auto&x:v.designDomain.regions)rs.push_back(region(x));return obj({{"contractVersion",version(v.contractVersion)},{"problemUid",v.problemUid},{"problemRevision",v.problemRevision},{"mesh",mesh(v.mesh)},{"materials",Value(std::move(ms))},{"regions",Value(std::move(rs))},{"targetVolumeFraction",v.designDomain.targetVolumeFraction},{"penalization",v.materialLaw.penalization},{"minimumStiffnessRatio",v.materialLaw.minimumStiffnessRatio},{"maximumIterations",v.settings.maximumIterations},{"densityMinimum",v.settings.densityMinimum},{"densityMaximum",v.settings.densityMaximum},{"moveLimit",v.settings.moveLimit},{"convergenceTolerance",v.settings.convergenceTolerance},{"filterRadius",v.settings.filterRadius},{"densityFilterEnabled",v.settings.densityFilterEnabled},{"sensitivityFilterEnabled",v.settings.sensitivityFilterEnabled}});}
OptimizationProblem readProblem(const Value&v){OptimizationProblem x;x.contractVersion=readVersion(field(v,"contractVersion"));x.problemUid=text(field(v,"problemUid"));x.problemRevision=uintv(field(v,"problemRevision"));x.mesh=readMesh(field(v,"mesh"));for(const auto&i:array(field(v,"materials")))x.materials.push_back(readMaterial(i));for(const auto&i:array(field(v,"regions")))x.designDomain.regions.push_back(readRegion(i));x.designDomain.targetVolumeFraction=real(field(v,"targetVolumeFraction"));x.materialLaw.penalization=real(field(v,"penalization"));x.materialLaw.minimumStiffnessRatio=real(field(v,"minimumStiffnessRatio"));x.settings.maximumIterations=uintv(field(v,"maximumIterations"));x.settings.densityMinimum=real(field(v,"densityMinimum"));x.settings.densityMaximum=real(field(v,"densityMaximum"));x.settings.moveLimit=real(field(v,"moveLimit"));x.settings.convergenceTolerance=real(field(v,"convergenceTolerance"));x.settings.filterRadius=real(field(v,"filterRadius"));if(const auto* enabled=optionalField(v,"densityFilterEnabled"))x.settings.densityFilterEnabled=boolean(*enabled);if(const auto* enabled=optionalField(v,"sensitivityFilterEnabled"))x.settings.sensitivityFilterEnabled=boolean(*enabled);return x;}
Value requestValue(const EvaluationRequest&v){Value::Array ds;for(const auto&x:v.elementDensities)ds.push_back(arr({Value(x.first),Value(x.second)}));return obj({{"contractVersion",version(v.contractVersion)},{"problemUid",v.problemUid},{"problemRevision",v.problemRevision},{"designRevision",v.designRevision},{"iteration",v.iteration},{"elementDensities",Value(std::move(ds))}});}
EvaluationRequest readRequest(const Value&v){EvaluationRequest x;x.contractVersion=readVersion(field(v,"contractVersion"));x.problemUid=text(field(v,"problemUid"));x.problemRevision=uintv(field(v,"problemRevision"));x.designRevision=uintv(field(v,"designRevision"));x.iteration=uintv(field(v,"iteration"));for(const auto&i:array(field(v,"elementDensities"))){const auto&a=array(i);if(a.size()!=2)throw std::runtime_error("density pair must contain two values");x.elementDensities.emplace_back(uintv(a[0]),real(a[1]));}return x;}
Value evaluationValue(const FEMEvaluation&v){Value::Array rs,ss,cs;for(const auto&x:v.responses)rs.push_back(response(x));for(const auto&x:v.sensitivities)ss.push_back(sensitivity(x));for(const auto&x:v.constraints)cs.push_back(constraint(x));return obj({{"contractVersion",version(v.contractVersion)},{"problemUid",v.problemUid},{"problemRevision",v.problemRevision},{"evaluatedDesignRevision",v.evaluatedDesignRevision},{"iteration",v.iteration},{"successful",v.successful},{"diagnostic",v.diagnostic},{"responses",Value(std::move(rs))},{"sensitivities",Value(std::move(ss))},{"constraints",Value(std::move(cs))}});}
FEMEvaluation readEvaluation(const Value&v){FEMEvaluation x;x.contractVersion=readVersion(field(v,"contractVersion"));x.problemUid=text(field(v,"problemUid"));x.problemRevision=uintv(field(v,"problemRevision"));x.evaluatedDesignRevision=uintv(field(v,"evaluatedDesignRevision"));x.iteration=uintv(field(v,"iteration"));x.successful=boolean(field(v,"successful"));x.diagnostic=text(field(v,"diagnostic"));for(const auto&i:array(field(v,"responses")))x.responses.push_back(readResponse(i));for(const auto&i:array(field(v,"sensitivities")))x.sensitivities.push_back(readSensitivity(i));for(const auto&i:array(field(v,"constraints")))x.constraints.push_back(readConstraint(i));return x;}
Value resultValue(const OptimizationResult&v){Value::Array ds,rs,cs;for(const auto&x:v.densities)ds.push_back(density(x));for(const auto&x:v.finalResponses)rs.push_back(response(x));for(const auto&x:v.finalConstraints)cs.push_back(constraint(x));return obj({{"contractVersion",version(v.contractVersion)},{"problemUid",v.problemUid},{"problemRevision",v.problemRevision},{"designRevision",v.designRevision},{"iterations",v.iterations},{"status",static_cast<int>(v.status)},{"achievedVolumeFraction",v.achievedVolumeFraction},{"densities",Value(std::move(ds))},{"finalResponses",Value(std::move(rs))},{"finalConstraints",Value(std::move(cs))},{"diagnostic",v.diagnostic}});}
OptimizationResult readResult(const Value&v){OptimizationResult x;x.contractVersion=readVersion(field(v,"contractVersion"));x.problemUid=text(field(v,"problemUid"));x.problemRevision=uintv(field(v,"problemRevision"));x.designRevision=uintv(field(v,"designRevision"));x.iterations=uintv(field(v,"iterations"));x.status=static_cast<OptimizationStatus>(intv(field(v,"status"),5,"OptimizationStatus"));x.achievedVolumeFraction=real(field(v,"achievedVolumeFraction"));for(const auto&i:array(field(v,"densities")))x.densities.push_back(readDensity(i));for(const auto&i:array(field(v,"finalResponses")))x.finalResponses.push_back(readResponse(i));for(const auto&i:array(field(v,"finalConstraints")))x.finalConstraints.push_back(readConstraint(i));x.diagnostic=text(field(v,"diagnostic"));return x;}
template<class T,class F> DecodeResult<T> decode(const std::string&s,const char*type,F fn){DecodeResult<T> r;try{r.value=fn(payload(Parser(s).parse(),type));r.successful=true;}catch(const std::exception&e){r.error=e.what();}return r;}
} // namespace

std::string encode(const data::OptimizationProblem&v){return stringify(envelope("OptimizationProblem",problemValue(v)));}
std::string encode(const data::EvaluationRequest&v){return stringify(envelope("EvaluationRequest",requestValue(v)));}
std::string encode(const data::FEMEvaluation&v){return stringify(envelope("FEMEvaluation",evaluationValue(v)));}
std::string encode(const data::OptimizationResult&v){return stringify(envelope("OptimizationResult",resultValue(v)));}
DecodeResult<data::OptimizationProblem> decodeOptimizationProblem(const std::string&s){return decode<data::OptimizationProblem>(s,"OptimizationProblem",readProblem);}
DecodeResult<data::EvaluationRequest> decodeEvaluationRequest(const std::string&s){return decode<data::EvaluationRequest>(s,"EvaluationRequest",readRequest);}
DecodeResult<data::FEMEvaluation> decodeFEMEvaluation(const std::string&s){return decode<data::FEMEvaluation>(s,"FEMEvaluation",readEvaluation);}
DecodeResult<data::OptimizationResult> decodeOptimizationResult(const std::string&s){return decode<data::OptimizationResult>(s,"OptimizationResult",readResult);}
} // namespace voidforge::json
