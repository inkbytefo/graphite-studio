#include "core/VectorSvg.h"
#include "core/Document.h"
#include "core/StagedFile.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace core {
namespace {
using Text = std::string_view;
using Attributes = std::unordered_map<Text, Text>;

void Require(bool valid, const char* error) {
    if (!valid) throw std::runtime_error(error);
}
bool Space(char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; }
bool Alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool Digit(char c) { return c >= '0' && c <= '9'; }
void Skip(Text& t, bool commas = false) {
    while (!t.empty() && (Space(t.front()) || (commas && t.front() == ','))) t.remove_prefix(1);
}
bool Eat(Text& t, Text prefix) {
    if (!t.starts_with(prefix)) return false;
    t.remove_prefix(prefix.size());
    return true;
}
Text Name(Text& t) {
    std::size_t count = 0;
    while (count < t.size() && (Alpha(t[count]) || Digit(t[count]) || t[count] == ':' || t[count] == '-' ||
        t[count] == '_')) ++count;
    Require(count && Alpha(t.front()), "Invalid SVG element or attribute name.");
    const auto name = t.substr(0, count);
    t.remove_prefix(count);
    return name;
}
float Number(Text& t) {
    Skip(t, true);
    Require(!t.empty(), "Missing SVG coordinate.");
    const bool plus = Eat(t, "+");
    Require(!t.empty() && (!plus || (t.front() != '-' && t.front() != '+')), "Invalid SVG number.");
    float result = 0;
    const auto parsed = std::from_chars(t.data(), t.data() + t.size(), result);
    Require(parsed.ec == std::errc{} && std::abs(result) <= MaxVectorCoordinate,
        "SVG number is invalid or outside the supported range.");
    t.remove_prefix(parsed.ptr - t.data());
    return result;
}
float Scalar(Text t, bool length = false) {
    const auto number = Number(t);
    if (length) Eat(t, "px");
    Skip(t);
    Require(t.empty(), "Unsupported SVG unit or numeric value.");
    return number;
}
Text Attribute(const Attributes& a, Text name, Text fallback = {}) {
    const auto it = a.find(name);
    return it == a.end() ? fallback : it->second;
}
float Value(const Attributes& a, Text name, float fallback = 0) {
    const auto raw = Attribute(a,name);
    return raw.empty() ? fallback : Scalar(raw, true);
}
VectorPoint Add(VectorPoint a, VectorPoint b) { return {a.x + b.x, a.y + b.y}; }
VectorPoint Toward(VectorPoint a, VectorPoint b, float t) {
    return {a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t};
}
VectorPoint Reflect(VectorPoint a, VectorPoint b) { return {2*a.x-b.x, 2*a.y-b.y}; }

std::vector<VectorContour> Path(Text d) {
    std::vector<VectorContour> result;
    VectorPoint pos{}, control{};
    char command = 0, previous = 0;
    std::size_t nodes = 0;
    const auto append = [&](VectorNode node) {
        Require(!result.empty() && !result.back().closed && ++nodes <= MaxVectorNodes, "Invalid or oversized SVG path.");
        result.back().nodes.push_back(node);
        pos = node.point;
    };
    for (;;) {
        Skip(d, true);
        if (d.empty()) break;
        if (Alpha(d.front())) { command = d.front(); d.remove_prefix(1); }
        Require(command, "SVG path is missing an instruction.");
        const bool relative = command >= 'a' && command <= 'z';
        const char cmd = relative ? static_cast<char>(command - ('a' - 'A')) : command;
        const auto point = [&] {
            const VectorPoint p{Number(d), Number(d)};
            return relative ? Add(p, pos) : p;
        };
        if (cmd == 'M') {
            Require(result.size() < MaxVectorContours, "Too many SVG contours.");
            result.push_back({});
            append(VectorCorner(point()));
            command = relative ? 'l' : 'L';
        } else if (cmd == 'Z') {
            Require(!result.empty() && !result.back().nodes.empty() && !result.back().closed, "Unexpected SVG close.");
            auto& contour = result.back();
            if (contour.nodes.size() > 2 && contour.nodes.front().point == contour.nodes.back().point) {
                contour.nodes.front().in = contour.nodes.back().in;
                contour.nodes.pop_back();
            }
            contour.closed = true;
            pos = contour.nodes.front().point;
            command = 0;
        } else if (cmd == 'L') append(VectorCorner(point()));
        else if (cmd == 'H') append(VectorCorner({Number(d) + (relative ? pos.x : 0), pos.y}));
        else if (cmd == 'V') append(VectorCorner({pos.x, Number(d) + (relative ? pos.y : 0)}));
        else if (cmd == 'C' || cmd == 'S' || cmd == 'Q' || cmd == 'T') {
            Require(!result.empty() && !result.back().nodes.empty() && !result.back().closed, "Expected SVG move command.");
            const auto here = pos;
            VectorPoint a, b, end;
            if (cmd == 'C' || cmd == 'S') {
                a = cmd == 'C' ? point() : previous == 'C' || previous == 'S' ? Reflect(here,control) : here;
                b = point(); end = point(); control = b;
            } else {
                const auto mid = cmd == 'Q' ? point() : previous == 'Q' || previous == 'T' ? Reflect(here,control) : here;
                end = point(); control = mid;
                a = Toward(here, mid, 2.f/3.f); b = Toward(end, mid, 2.f/3.f);
            }
            result.back().nodes.back().out = a;
            append({end, b, end});
        } else throw std::runtime_error("Unsupported SVG path instruction (elliptical arcs must be converted to curves).");
        previous = cmd;
    }
    return result;
}

struct Matrix {
    float a=1,b=0,c=0,d=1,e=0,f=0;
    VectorPoint Map(VectorPoint p) const { return {a*p.x+c*p.y+e,b*p.x+d*p.y+f}; }
};
Matrix operator*(const Matrix& a, const Matrix& b) {
    const auto [x,y]=a.Map({b.e,b.f});
    return {a.a*b.a+a.c*b.b,a.b*b.a+a.d*b.b,a.a*b.c+a.c*b.d,a.b*b.c+a.d*b.d,x,y};
}
Matrix Transform(Text t) {
    Matrix result;
    for (;;) {
        Skip(t, true);
        if (t.empty()) return result;
        const auto fn = Name(t);
        Skip(t); Require(Eat(t,"("), "Invalid SVG transform.");
        Matrix m;
        if (fn == "matrix") m = {Number(t),Number(t),Number(t),Number(t),Number(t),Number(t)};
        else if (fn == "translate") {
            m.e=Number(t); Skip(t,true); if (!t.starts_with(")")) m.f=Number(t);
        } else if (fn == "scale") {
            m.a=Number(t); Skip(t,true); m.d=t.starts_with(")") ? m.a : Number(t);
        } else if (fn == "rotate") {
            const auto r=Number(t)*std::numbers::pi_v<float>/180;
            m.a=m.d=std::cos(r);m.b=std::sin(r);m.c=-m.b;
            Skip(t,true);
            if (!t.starts_with(")")) {
                const float x=Number(t),y=Number(t);
                m.e=x-m.a*x-m.c*y;m.f=y-m.b*x-m.d*y;
            }
        } else throw std::runtime_error("Unsupported SVG transform.");
        Skip(t); Require(Eat(t,")"), "Invalid SVG transform argument list.");
        result=result*m;
    }
}
std::array<std::uint8_t,4> Paint(Text t) {
    if (t == "none") return {};
    if (t == "black") return {0,0,0,255};
    if (t == "white") return {255,255,255,255};
    Require(Eat(t,"#") && (t.size() == 3 || t.size() == 6), "Use solid SVG hex paints or none.");
    const auto count = t.size();
    std::array<std::uint8_t,4> color{0,0,0,255};
    for (int i=0;i<3;++i) {
        auto hex=t.substr(i*(count/3),count/3);
        unsigned n=0;
        const auto ret=std::from_chars(hex.data(),hex.data()+hex.size(),n,16);
        Require(ret.ec==std::errc{} && ret.ptr==hex.data()+hex.size(), "Invalid SVG color.");
        color[i]=static_cast<std::uint8_t>(count==3 ? n*17 : n);
    }
    return color;
}
struct State {
    VectorShape style;
    Matrix transform;
    float fillOpacity = 1, strokeOpacity = 1;
    Text element;
};
State Apply(State state, const Attributes& attrs, Text tag) {
    if (attrs.contains("fill")) state.style.fill=Paint(attrs.at("fill"));
    if (attrs.contains("stroke")) state.style.stroke=Paint(attrs.at("stroke"));
    if (attrs.contains("stroke-width")) state.style.strokeWidth=Scalar(attrs.at("stroke-width"),true);
    if (attrs.contains("fill-rule")) {
        const auto rule=attrs.at("fill-rule");
        Require(rule=="evenodd" || rule=="nonzero","Unsupported SVG fill rule.");
        state.style.rule=rule=="evenodd"?VectorFillRule::EvenOdd:VectorFillRule::NonZero;
    }
    if (attrs.contains("stroke-linecap")) {
        const auto value=attrs.at("stroke-linecap");
        Require(value=="round" || value=="butt" || value=="square","Unsupported SVG line cap.");
        state.style.cap=value=="round"?VectorStrokeCap::Round:value=="square"?VectorStrokeCap::Square:VectorStrokeCap::Butt;
    }
    if (attrs.contains("stroke-linejoin")) {
        const auto value=attrs.at("stroke-linejoin");
        Require(value=="round" || value=="bevel" || value=="miter","Unsupported SVG line join.");
        state.style.join=value=="round"?VectorStrokeJoin::Round:value=="bevel"?VectorStrokeJoin::Bevel:VectorStrokeJoin::Miter;
    }
    if (attrs.contains("stroke-miterlimit")) state.style.miterLimit=Scalar(attrs.at("stroke-miterlimit"));
    if (attrs.contains("fill-opacity")) state.fillOpacity=Scalar(attrs.at("fill-opacity"));
    if (attrs.contains("stroke-opacity")) state.strokeOpacity=Scalar(attrs.at("stroke-opacity"));
    Require(state.fillOpacity>=0 && state.fillOpacity<=1 && state.strokeOpacity>=0 && state.strokeOpacity<=1,
        "Invalid SVG opacity.");
    if (attrs.contains("transform")) state.transform=state.transform*Transform(attrs.at("transform"));
    for (const auto& [key,value] : attrs) {
        if (key=="id" || key=="xmlns" || key=="version" || key=="role" || key=="aria-label" ||
            key=="fill" || key=="stroke" || key=="stroke-width" || key=="fill-rule" || key=="fill-opacity" ||
            key=="stroke-opacity" || key=="stroke-linecap" || key=="stroke-linejoin" ||
            key=="stroke-miterlimit" || key=="transform") continue;
        if (tag=="svg" && (key=="width"||key=="height"||key=="viewBox")) continue;
        if (tag=="path" && key=="d") continue;
        if (tag=="rect" && (key=="x"||key=="y"||key=="width"||key=="height")) continue;
        if ((tag=="ellipse"||tag=="circle") && (key=="cx"||key=="cy"||
            (tag=="ellipse" && (key=="rx"||key=="ry")) || (tag=="circle"&&key=="r"))) continue;
        if (tag=="line" && (key=="x1"||key=="y1"||key=="x2"||key=="y2")) continue;
        if ((tag=="polygon"||tag=="polyline") && key=="points") continue;
        throw std::runtime_error("Unsupported SVG attribute: " + std::string(key));
    }
    state.element=tag;
    return state;
}
void AddShape(SvgVectors& result, State state, const Attributes& attrs) {
    auto& shape=state.style;
    const auto tag=state.element;
    if (tag=="path") shape.contours=Path(Attribute(attrs,"d"));
    else if (tag=="rect") {
        const auto x=Value(attrs,"x"),y=Value(attrs,"y"),w=Value(attrs,"width"),h=Value(attrs,"height");
        Require(w>0 && h>0,"Invalid SVG rectangle dimensions.");
        shape.contours=VectorRectangle({x,y},{x+w,y+h}).contours;
    } else if (tag=="circle" || tag=="ellipse") {
        const auto x=Value(attrs,"cx"),y=Value(attrs,"cy"),rx=Value(attrs,tag=="circle"?"r":"rx"),
                   ry=Value(attrs,tag=="circle"?"r":"ry");
        Require(rx>0 && ry>0,"Invalid SVG ellipse dimensions.");
        shape.contours=VectorEllipse({x-rx,y-ry},{x+rx,y+ry}).contours;
    } else if (tag=="line") {
        shape.contours={{{VectorCorner({Value(attrs,"x1"),Value(attrs,"y1")}),
                          VectorCorner({Value(attrs,"x2"),Value(attrs,"y2")})},false}};
    } else {
        VectorContour contour;
        contour.closed=tag=="polygon";
        auto pts=Attribute(attrs,"points");
        for (Skip(pts,true);!pts.empty();Skip(pts,true)) {
            Require(contour.nodes.size()<MaxVectorNodes,"Too many SVG points.");
            contour.nodes.push_back(VectorCorner({Number(pts),Number(pts)}));
        }
        shape.contours.push_back(std::move(contour));
    }
    shape.fill[3]=static_cast<std::uint8_t>(std::lround(shape.fill[3]*state.fillOpacity));
    shape.stroke[3]=static_cast<std::uint8_t>(std::lround(shape.stroke[3]*state.strokeOpacity));
    const auto& m=state.transform;
    if (shape.stroke[3] && shape.strokeWidth>0) {
        const float sx=std::hypot(m.a,m.b),sy=std::hypot(m.c,m.d);
        Require(std::abs(sx-sy)<.001f && std::abs(m.a*m.c+m.b*m.d)<.001f,"Convert skewed or non-uniform SVG strokes to outlines.");
        shape.strokeWidth*=sx;
    }
    for (auto& contour:shape.contours)
        for (auto& node:contour.nodes)
            for (auto* p:{&node.point,&node.in,&node.out}) *p=m.Map(*p);
    result.artwork.push_back(std::move(shape));
    Require(ValidVectors(result.artwork),"SVG vector geometry or style exceeds the supported limits.");
}

void ViewBox(SvgVectors& result, State& state, const Attributes& attrs) {
    auto view=Attribute(attrs,"viewBox");
    float x=0,y=0,w=300,h=150;
    if (!view.empty()) {
        x=Number(view);y=Number(view);w=Number(view);h=Number(view);Skip(view,true);
        Require(view.empty() && w>0 && h>0,"Invalid SVG viewBox.");
    } else {
        w=Value(attrs,"width",w);h=Value(attrs,"height",h);
    }
    const auto width=Value(attrs,"width",w),height=Value(attrs,"height",h);
    Require(width>0 && height>0,"Invalid SVG dimensions.");
    result.width=static_cast<int>(std::ceil(width));result.height=static_cast<int>(std::ceil(height));
    Require(Document::ValidDimensions(result.width,result.height),"SVG exceeds canvas limits.");
    const auto scale=std::min(width/w,height/h);
    state.transform=state.transform*Matrix{scale,0,0,scale,(width-w*scale)/2-x*scale,(height-h*scale)/2-y*scale};
}
}

bool ParseVectorSvg(std::string_view t,SvgVectors& result,std::string& error) {
    try {
        Require(t.size()<=MaxSvgBytes && t.find('\0')==Text::npos,"SVG is too large or invalid.");
        SvgVectors next;
        State initial;initial.style.fill={0,0,0,255};initial.style.rule=VectorFillRule::NonZero;
        initial.style.cap=VectorStrokeCap::Butt;initial.style.join=VectorStrokeJoin::Miter;
        std::vector<State> stack;
        bool root=false;
        Eat(t,"\xef\xbb\xbf");
        for (;;) {
            Skip(t);
            if (t.empty()) break;
            if (Eat(t,"<!--")) {
                const auto end=t.find("-->");
                Require(end!=Text::npos,"Unclosed SVG comment.");
                t.remove_prefix(end+3);continue;
            }
            if (!root && Eat(t,"<?xml")) {
                const auto end=t.find("?>");Require(end!=Text::npos,"Unclosed XML declaration.");
                t.remove_prefix(end+2);continue;
            }
            Require(Eat(t,"<"),"Unexpected SVG text.");
            if (Eat(t,"/")) {
                const auto tag=Name(t);Skip(t);
                Require(!stack.empty() && stack.back().element==tag && Eat(t,">"),"Mismatched SVG closing tag.");
                stack.pop_back();continue;
            }
            const auto tag=Name(t);
            Require((!root && tag=="svg") || (root && !stack.empty() && tag!="svg"),"Expected one SVG root.");
            Require(stack.empty() || stack.back().element=="svg" || stack.back().element=="g", "SVG drawing elements cannot contain children.");
            Require(tag=="svg"||tag=="g"||tag=="path"||tag=="rect"||tag=="circle"||tag=="ellipse"||
                tag=="line"||tag=="polygon"||tag=="polyline"||tag=="title"||tag=="desc","Unsupported SVG element.");
            Attributes attrs;
            bool empty=false;
            for (;;) {
                Skip(t);
                if (Eat(t,"/>")) {empty=true;break;}
                if (Eat(t,">")) break;
                const auto name=Name(t);Skip(t);Require(Eat(t,"="),"Invalid SVG attribute.");Skip(t);
                Require(!t.empty() && (t.front()=='\''||t.front()=='"'),"Attribute must be quoted.");
                const char q=t.front();t.remove_prefix(1);
                const auto end=t.find(q);
                Require(end!=Text::npos,"Unclosed SVG attribute.");
                const auto value=t.substr(0,end);t.remove_prefix(end+1);
                Require(value.find_first_of("<&")==Text::npos && attrs.size()<24 && attrs.emplace(name,value).second,
                    "SVG entities, duplicate attributes and oversized tags are unsupported.");
            }
            if (tag=="title"||tag=="desc") {
                if (empty) continue;
                const auto end=t.find('<');
                Require(end!=Text::npos,"Unclosed SVG metadata.");
                t.remove_prefix(end);
                const auto closing=tag=="title"?"</title>":"</desc>";
                Require(Eat(t,closing),"Unexpected SVG metadata.");
                continue;
            }
            auto state=Apply(stack.empty()?initial:stack.back(),attrs,tag);
            if (tag=="svg") {root=true;ViewBox(next,state,attrs);}
            else if (tag!="g") AddShape(next,state,attrs);
            if (!empty) {
                Require(stack.size()<16,"SVG group nesting is too deep.");
                stack.push_back(std::move(state));
            }
        }
        Require(root && stack.empty(),"Missing SVG root or closing tag.");
        result=std::move(next);
        error.clear();
        return true;
    } catch (const std::exception& e) {error=e.what();return false;}
}

std::string EncodeVectorSvg(const VectorArtwork& artwork,Rect view) {
    Require(ValidVectors(artwork) && !view.Empty(),"Invalid vector export.");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::setprecision(std::numeric_limits<float>::max_digits10);
    out<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""<<view.w<<"\" height=\""<<view.h<<"\" viewBox=\""
       <<view.x<<' '<<view.y<<' '<<view.w<<' '<<view.h<<"\">\n";
    const auto point=[&](VectorPoint p){out<<p.x<<' '<<p.y;};
    const auto paint=[&](const char* name,const auto& c){
        out<<' '<<name<<"=\"";
        if (!c[3]) {out<<"none\"";return;}
        out<<'#'<<std::hex<<std::setfill('0')<<std::setw(2)<<int(c[0])<<std::setw(2)<<int(c[1])<<std::setw(2)<<int(c[2])<<std::dec<<'"';
        if(c[3]!=255) out<<' '<<name<<"-opacity=\""<<(float(c[3])/255.f)<<'"';
    };
    for (const auto& shape:artwork) {
        out<<"  <path d=\"";
        for (const auto& contour:shape.contours) {
            out<<'M';point(contour.nodes.front().point);
            const auto count=contour.nodes.size();
            for (std::size_t i=0;i<count-(contour.closed?0:1);++i) {
                const auto& a=contour.nodes[i];
                const auto& b=contour.nodes[(i+1)%count];
                if (a.point==a.out && b.point==b.in) {
                    if (i+1<count) {out<<'L';point(b.point);}
                } else {
                    out<<'C';point(a.out);out<<' ';point(b.in);out<<' ';point(b.point);
                }
            }
            if(contour.closed)out<<'Z';
        }
        out<<'"';
        paint("fill",shape.fill);paint("stroke",shape.stroke);
        out<<" fill-rule=\""<<(shape.rule==VectorFillRule::EvenOdd?"evenodd":"nonzero")<<"\" stroke-width=\""
           <<shape.strokeWidth<<"\" stroke-linecap=\""<<(shape.cap==VectorStrokeCap::Round?"round":shape.cap==VectorStrokeCap::Square?"square":"butt")
           <<"\" stroke-linejoin=\""<<(shape.join==VectorStrokeJoin::Round?"round":shape.join==VectorStrokeJoin::Bevel?"bevel":"miter")
           <<"\" stroke-miterlimit=\""<<shape.miterLimit<<"\"/>\n";
    }
    out<<"</svg>\n";
    return out.str();
}

bool ReadVectorSvg(const std::filesystem::path& path,SvgVectors& result,std::string& error) {
    try {
        Require(std::filesystem::file_size(path)<=MaxSvgBytes,"SVG file is too large.");
        std::ifstream in(path,std::ios::binary);
        Require(bool(in),"Could not open SVG file.");
        std::string bytes(MaxSvgBytes+1,'\0');
        in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        Require(!in.bad(),"Could not read SVG file.");
        bytes.resize(static_cast<std::size_t>(in.gcount()));
        return ParseVectorSvg(bytes,result,error);
    } catch(const std::exception& e) {error=e.what();return false;}
}
bool CanExportSelectedVectors(const LayerStack& layers) {
    const auto* layer=layers.Selected();
    return layer && layer->props.vectors && !layer->props.vectors->empty() && !layer->mask &&
        !layer->props.clipped && layer->props.opacity==1 && layer->props.blend==BlendMode::Normal;
}

bool ExportSelectedVectors(const LayerStack& layers,const std::filesystem::path& path,
                           std::string& error,bool replace) {
    if(!CanExportSelectedVectors(layers)) {
        error="Choose a non-empty, unmasked vector layer at normal blend and full opacity.";
        return false;
    }
    return SaveVectorSvg(path,*layers.Selected()->props.vectors,layers.CanvasBounds(),error,replace);
}
bool SaveVectorSvg(const std::filesystem::path& path,const VectorArtwork& artwork,Rect view,
                   std::string& error,bool replace) {
    try {
        const auto extension=PathText(path.extension());
        Require(extension==".svg"||extension==".SVG","Use an .svg extension for vector export.");
        const auto bytes=EncodeVectorSvg(artwork,view);
        Require(bytes.size()<=MaxSvgBytes,"SVG exceeds the interchange size limit.");
        StagedFile stage(path);
        std::ofstream out(stage.Temporary(),std::ios::binary);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        out.close();stage.Publish(replace);return true;
    } catch(const std::exception& e) {error=e.what();return false;}
}
}
