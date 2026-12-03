#include "gui/CanvasView.h"
#include "gui/NativeAccessibility.h"
#include "gui/Theme.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace gui {
namespace {
using core::VectorPoint;
using core::VectorNode;
using core::VectorContour;
using core::VectorShape;
using core::VectorArtwork;

VectorPoint Mix(VectorPoint a, VectorPoint b, float t) {
    return {a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t};
}
VectorPoint Delta(VectorPoint a, VectorPoint b) { return {a.x-b.x,a.y-b.y}; }
void Shift(VectorPoint& p, VectorPoint delta) { p.x+=delta.x;p.y+=delta.y; }
VectorPoint Cubic(const VectorNode& a,const VectorNode& b,float t) {
    return Mix(Mix(Mix(a.point,a.out,t),Mix(a.out,b.in,t),t),
               Mix(Mix(a.out,b.in,t),Mix(b.in,b.point,t),t),t);
}
float NearSegment(VectorPoint p,VectorPoint a,VectorPoint b,float& t) {
    const auto d=Delta(b,a),o=Delta(p,a);
    const auto k=d.x*d.x+d.y*d.y;
    t=k>0?std::clamp((o.x*d.x+o.y*d.y)/k,0.f,1.f):0.f;
    const auto q=Delta(p,Mix(a,b,t));
    return std::hypot(q.x,q.y);
}
bool Hit(const VectorShape& shape, VectorPoint point, float tolerance) {
    int winding=0;
    for (const auto& contour:shape.contours) {
        if(contour.nodes.empty()) continue;
        const auto size=contour.nodes.size(), count=size-(contour.closed||shape.fill[3]?0:1);
        for (std::size_t i=0;i<count;++i) {
            const auto& a=contour.nodes[i];
            const auto& b=contour.nodes[(i+1)%size];
            auto last=a.point;
            for (int j=1;j<=12;++j) {
                const auto next=Cubic(a,b,j/12.f);
                float t;
                if (shape.stroke[3] && (contour.closed || i+1<size) &&
                    NearSegment(point,last,next,t)<shape.strokeWidth*.5f+tolerance) return true;
                if ((last.y<=point.y&&next.y>point.y)||(next.y<=point.y&&last.y>point.y)) {
                    const auto cross=last.x+(point.y-last.y)*(next.x-last.x)/(next.y-last.y);
                    if (cross>point.x) winding+=next.y>last.y?1:-1;
                }
                last=next;
            }
        }
    }
    return shape.fill[3] && (shape.rule==core::VectorFillRule::EvenOdd ? winding%2!=0 : winding!=0);
}
void Split(VectorContour& contour,std::size_t i,float t) {
    const auto next=(i+1)%contour.nodes.size();
    auto& a=contour.nodes[i];auto& b=contour.nodes[next];
    const auto p01=Mix(a.point,a.out,t),p12=Mix(a.out,b.in,t),p23=Mix(b.in,b.point,t);
    const auto p012=Mix(p01,p12,t),p123=Mix(p12,p23,t);
    a.out=p01;b.in=p23;
    contour.nodes.insert(contour.nodes.begin()+i+1,{Mix(p012,p123,t),p012,p123});
}
VectorShape DraftShape(bool ellipse,VectorPoint a,VectorPoint b) {
    return ellipse ? core::VectorEllipse(a,b) : core::VectorRectangle(a,b);
}
std::array<std::uint8_t,4> Color(const std::array<float,4>& rgba) {
    std::array<std::uint8_t,4> out{};
    for (std::size_t i=0;i<4;++i) out[i]=static_cast<std::uint8_t>(std::lround(std::clamp(rgba[i],0.f,1.f)*255));
    return out;
}
void ColorFloats(const std::array<std::uint8_t,4>& bytes,std::array<float,4>& rgba) {
    for (std::size_t i=0;i<4;++i) rgba[i]=bytes[i]/255.f;
}
}

void CanvasView::ResetVectorInteraction() {
    auto mode=m_Vector.mode;
    auto fill=m_Vector.fill,stroke=m_Vector.stroke;
    const auto width=m_Vector.width;
    m_Vector={};
    m_Vector.mode=mode;m_Vector.fill=fill;m_Vector.stroke=stroke;m_Vector.width=width;
}

bool CanvasView::AppendVector(VectorShape shape) {
    if (!m_Document) return false;
    auto& stack=m_Document->layers;
    shape.fill=Color(m_Vector.fill);shape.stroke=Color(m_Vector.stroke);shape.strokeWidth=m_Vector.width;
    const auto* layer=stack.Selected();
    auto paths=layer && layer->props.vectors && !stack.EditingMask() ? *layer->props.vectors : VectorArtwork{};
    paths.push_back(std::move(shape));
    if(!core::ValidVectors(paths)) return false;
    bool ok;
    if(layer && layer->props.vectors && !stack.EditingMask()) {
        ok=core::commands::SetVectors(*m_Document,layer->id,std::move(paths),"Draw vector shape");
    } else {
        ok=core::commands::RunBatch(*m_Document,"Draw vector shape",[&] {
            return core::commands::AddLayer(*m_Document,core::LayerKind::Vector,"Vector artwork") &&
                core::commands::SetVectors(*m_Document,stack.Selected()->id,std::move(paths));
        });
    }
    if (ok) {
        m_Vector.layer=stack.Selected()->id;m_Vector.source=stack.Selected()->props.vectors;
        m_Vector.selected=static_cast<int>(m_Vector.source->size())-1;
    }
    return ok;
}

void CanvasView::FinishVectorPen(bool closed) {
    if(m_Vector.pen.nodes.size()<2) return;
    m_Vector.pen.closed=closed;
    VectorShape shape;
    shape.contours.push_back(std::move(m_Vector.pen));
    m_Vector.pen={};m_Vector.penDown=false;
    if(!AppendVector(std::move(shape))) m_Vector.error="Could not create the path (layer lock or vector limits).";
}

bool CanvasView::CommitVectorShape(VectorShape shape, const char* label) {
    if (!m_Document || !m_Vector.source || m_Vector.selected<0 ||
        std::size_t(m_Vector.selected)>=m_Vector.source->size()) return false;
    const auto* layer=m_Document->layers.Find(m_Vector.layer);
    if (!layer || layer->props.vectors!=m_Vector.source) return false;
    auto paths=*m_Vector.source;
    if (shape.contours.empty()) {
        paths.erase(paths.begin()+m_Vector.selected);
        m_Vector.selected=-1;m_Vector.contour=m_Vector.node=-1;
    } else paths[m_Vector.selected]=std::move(shape);
    if (!core::commands::SetVectors(*m_Document,m_Vector.layer,std::move(paths),label)) return false;
    m_Vector.source=layer->props.vectors;
    m_Vector.error=nullptr;
    return true;
}

bool CanvasView::HandleVectorInput(bool hovered,bool inside,ImVec2 p) {
    using Mode=VectorMode;
    auto& s=m_Vector;
    const auto& io=ImGui::GetIO();
    const auto* layer=m_Document->layers.Selected();
    const auto id=layer?layer->id:0;
    const auto source=layer && !m_Document->layers.EditingMask()?layer->props.vectors:nullptr;
    if (id!=s.layer || source!=s.source) {
        ResetVectorInteraction();
        s.layer=id;s.source=source;
    }
    if (io.AppFocusLost || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ResetVectorInteraction();return true;
    }
    if (!hovered && !s.penDown && !s.shapeDown && !s.dragging) return false;
    const bool down=ImGui::IsMouseDown(ImGuiMouseButton_Left);
    const bool clicked=hovered&&inside&&ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const VectorPoint point{std::clamp(p.x,-core::MaxVectorCoordinate,core::MaxVectorCoordinate),
                            std::clamp(p.y,-core::MaxVectorCoordinate,core::MaxVectorCoordinate)};
    const auto px=[&](VectorPoint a,VectorPoint b){return std::hypot(a.x-b.x,a.y-b.y)*Zoom();};
    if (s.mode==Mode::Pen) {
        if (!s.penDown && ImGui::IsKeyPressed(ImGuiKey_Enter)) {FinishVectorPen(false);return true;}
        if (clicked) {
            s.error=nullptr;
            if (s.pen.nodes.size()>2 && px(s.pen.nodes.front().point,point)<10.f) {FinishVectorPen(true);return true;}
            if (s.pen.nodes.size()<core::MaxVectorNodes &&
                (s.pen.nodes.empty() || px(s.pen.nodes.back().point,point)>2)) {
                s.pen.nodes.push_back(core::VectorCorner(point));s.penDown=true;
            }
        }
        if (s.penDown && !s.pen.nodes.empty()) {
            auto& node=s.pen.nodes.back();
            if(px(node.point,point)>3 || node.out!=node.point) {
                node.out=point;
                node.in={2*node.point.x-point.x,2*node.point.y-point.y};
            }
            if (!down) s.penDown=false;
        }
        return true;
    }
    if (s.mode==Mode::Rectangle || s.mode==Mode::Ellipse) {
        if (clicked) {s.start=point;s.now=point;s.shapeDown=true;s.error=nullptr;}
        if (s.shapeDown) {
            s.now=point;
            if (!down) {
                s.shapeDown=false;
                if (std::abs(point.x-s.start.x)>1 && std::abs(point.y-s.start.y)>1 &&
                    !AppendVector(DraftShape(s.mode==Mode::Ellipse,s.start,point))) s.error="Could not create the shape.";
            }
        }
        return true;
    }
    if (!source) return true;
    if (s.selected>=0 && std::size_t(s.selected)>=source->size()) s.selected=-1;
    if (s.selected>=0 && ImGui::IsKeyPressed(ImGuiKey_Delete) && !io.KeyCtrl &&
        !io.KeyShift && !io.KeyAlt && !io.KeySuper) {
        auto shape=(*source)[s.selected];
        if(s.mode==Mode::Node) {
            if (s.contour<0||s.node<0) return true;
            auto& contour=shape.contours[s.contour];
            if(contour.nodes.size()>2) contour.nodes.erase(contour.nodes.begin()+s.node);
            else shape.contours.erase(shape.contours.begin()+s.contour);
            s.contour=s.node=-1;
        } else shape.contours.clear();
        if(!CommitVectorShape(std::move(shape),"Delete vector element")) s.error="Could not remove the vector element.";
        return true;
    }
    if (clicked) {
        s.error=nullptr;
        if (s.mode==Mode::Node && s.selected>=0) {
            auto shape=(*source)[s.selected];
            if (io.KeyCtrl) {
                float best=9.f/Zoom(),t0=.5f;
                int ci=-1,ni=-1;
                for (std::size_t c=0;c<shape.contours.size();++c) {
                    const auto& contour=shape.contours[c];
                    const auto size=contour.nodes.size(),count=size-(contour.closed?0:1);
                    for (std::size_t i=0;i<count;++i) {
                        const auto& a=contour.nodes[i];const auto& b=contour.nodes[(i+1)%size];
                        auto last=a.point;
                        for(int j=1;j<=24;++j) {
                            const auto next=Cubic(a,b,j/24.f);
                            float t;const auto dist=NearSegment(point,last,next,t);
                            if(dist<best){best=dist;ci=int(c);ni=int(i);t0=(j-1+t)/24.f;}
                            last=next;
                        }
                    }
                }
                if(ci>=0 && t0>.01f && t0<.99f){
                    Split(shape.contours[ci],ni,t0);
                    if(CommitVectorShape(std::move(shape),"Insert path node")){s.contour=ci;s.node=ni+1;}
                    else s.error="Could not add a node.";
                    return true;
                }
            }
            float best=11.f;
            int c0=-1,n0=-1,h0=0;
            for (std::size_t c=0;c<shape.contours.size();++c) {
                const auto& contour=shape.contours[c];
                for (std::size_t n=0;n<contour.nodes.size();++n) {
                    const auto& node=contour.nodes[n];
                    const float a=px(node.point,point);
                    if (a<best){best=a;c0=int(c);n0=int(n);h0=0;}
                    if (int(c)==s.contour && int(n)==s.node) {
                        for (int h:{-1,1}) {
                            const auto pos=h<0?node.in:node.out;
                            const float d=px(pos,point);
                            if(pos!=node.point && d<best){best=d;c0=int(c);n0=int(n);h0=h;}
                        }
                    }
                }
            }
            if(c0>=0) {
                s.contour=c0;s.node=n0;s.handle=h0;s.start=point;s.dragging=true;s.preview=std::move(shape);
                return true;
            }
        }
        s.selected=-1;s.contour=s.node=-1;
        for(int i=static_cast<int>(source->size())-1;i>=0;--i)
            if(Hit((*source)[i],point,7.f/Zoom())){s.selected=i;break;}
        if(s.selected>=0) {
            if(s.mode==Mode::Object){s.start=point;s.dragging=true;s.preview=(*source)[s.selected];}
        }
    }
    if(s.dragging && s.selected>=0) {
        s.preview=(*source)[s.selected];
        const auto delta=Delta(point,s.start);
        if (s.mode==Mode::Object) core::MoveVectorShape(s.preview,delta);
        else {
            auto& node=s.preview.contours[s.contour].nodes[s.node];
            if(s.handle==0){Shift(node.point,delta);Shift(node.in,delta);Shift(node.out,delta);}
            else Shift(s.handle<0?node.in:node.out,delta);
        }
        if(!down) {
            s.dragging=false;
            if(px(point,s.start)>1 && !CommitVectorShape(std::move(s.preview),"Move vector geometry"))
                s.error="Could not move the vector geometry.";
        }
    }
    return true;
}

void CanvasView::DrawVectorOverlay(ImDrawList& draw) const {
    const auto& s=m_Vector;
    const auto accent=ImGui::GetColorU32(ActiveAccent());
    const auto screen=[&](VectorPoint p){return ToScreen({p.x,p.y});};
    const auto contour=[&](const VectorContour& c,bool nodes,int ci) {
        const auto count=c.nodes.size();
        if (!count) return;
        for(std::size_t i=0;i<count-(c.closed?0:1);++i) {
            const auto& a=c.nodes[i];const auto& b=c.nodes[(i+1)%count];
            draw.AddBezierCubic(screen(a.point),screen(a.out),screen(b.in),screen(b.point),accent,1.6f);
        }
        if(nodes) for(std::size_t i=0;i<count;++i) {
            const auto& n=c.nodes[i];const auto p=screen(n.point);
            const bool selected=ci==s.contour && int(i)==s.node;
            draw.AddRectFilled({p.x-3.5f,p.y-3.5f},{p.x+3.5f,p.y+3.5f},selected?accent:IM_COL32(25,29,34,255));
            draw.AddRect({p.x-3.5f,p.y-3.5f},{p.x+3.5f,p.y+3.5f},accent);
            if(selected || s.mode==VectorMode::Pen)
                for (const auto handle:{n.in,n.out}) {
                    if(handle==n.point) continue;
                    const auto q=screen(handle);
                    draw.AddLine(p,q,accent,1);
                    draw.AddCircleFilled(q,3.5f,accent);
                }
        }
    };
    if(s.mode==VectorMode::Pen) contour(s.pen,true,-2);
    if(s.shapeDown) {
        const auto shape=DraftShape(s.mode==VectorMode::Ellipse,s.start,s.now);
        contour(shape.contours[0],false,0);
    }
    if ((s.mode==VectorMode::Object||s.mode==VectorMode::Node) && s.source&&s.selected>=0 &&
        std::size_t(s.selected)<s.source->size()) {
        const auto& shape=s.dragging?s.preview:(*s.source)[s.selected];
        for (std::size_t i=0;i<shape.contours.size();++i) contour(shape.contours[i],s.mode==VectorMode::Node,int(i));
    }
}

void CanvasView::RenderVectorControls() {
    auto& s=m_Vector;
    int mode=static_cast<int>(s.mode);
    ImGui::SetNextItemWidth(125.0f*ImGui::GetFontSize()/15.0f);
    if(ImGui::Combo("##VectorMode",&mode,"Vector Pen\0Objects\0Nodes\0Rectangle\0Ellipse\0")) {
        const auto layer=s.layer;const auto source=s.source;const auto selected=s.selected;
        ResetVectorInteraction();s.mode=static_cast<VectorMode>(mode);
        s.layer=layer;s.source=source;s.selected=selected;
    }
    ImGui::SetItemTooltip("Choose a vector tool");
    ImGui::SameLine();
    if(AccessibleButton("Fill & stroke…")) {
        if(s.source&&s.selected>=0&&std::size_t(s.selected)<s.source->size()&&s.mode!=VectorMode::Pen) {
            const auto& shape=(*s.source)[s.selected];
            ColorFloats(shape.fill,s.fill);ColorFloats(shape.stroke,s.stroke);s.width=shape.strokeWidth;
        }
        ImGui::OpenPopup("Vector style");
    }
    if(ImGui::BeginPopup("Vector style")) {
        ImGui::ColorEdit4("Fill",s.fill.data(),ImGuiColorEditFlags_AlphaBar|ImGuiColorEditFlags_Float);
        ImGui::ColorEdit4("Stroke",s.stroke.data(),ImGuiColorEditFlags_AlphaBar|ImGuiColorEditFlags_Float);
        ImGui::DragFloat("Stroke (px)",&s.width,.1f,0,core::MaxVectorStroke,"%.1f",ImGuiSliderFlags_AlwaysClamp);
        if(s.source&&s.selected>=0&&std::size_t(s.selected)<s.source->size()&&s.mode!=VectorMode::Pen) {
            auto shape=(*s.source)[s.selected];
            if (AccessibleButton("Apply style")) {
                shape.fill=Color(s.fill);shape.stroke=Color(s.stroke);shape.strokeWidth=s.width;
                if(!CommitVectorShape(shape,"Change vector style"))s.error="Could not change the vector style.";
                ImGui::CloseCurrentPopup();
            }
            if(ImGui::CollapsingHeader("Object transform")) {
                ImGui::DragFloat("Scale X",&s.scaleX,.01f,.05f,20.f);
                ImGui::DragFloat("Scale Y",&s.scaleY,.01f,.05f,20.f);
                ImGui::DragFloat("Rotation",&s.degrees,1,-180,180);
                if(AccessibleButton("Apply transform")) {
                    auto& first=shape.contours.front().nodes.front().point;
                    auto lo=first,hi=first;
                    for(const auto& c:shape.contours)for(const auto& n:c.nodes){
                        lo.x=std::min(lo.x,n.point.x);lo.y=std::min(lo.y,n.point.y);
                        hi.x=std::max(hi.x,n.point.x);hi.y=std::max(hi.y,n.point.y);
                    }
                    const auto pivot=Mix(lo,hi,.5f);
                    const float r=s.degrees*std::numbers::pi_v<float>/180,cosine=std::cos(r),sine=std::sin(r);
                    for(auto& c:shape.contours)for(auto& n:c.nodes)for(auto* p:{&n.point,&n.in,&n.out}){
                        const float x=(p->x-pivot.x)*s.scaleX,y=(p->y-pivot.y)*s.scaleY;
                        *p={pivot.x+x*cosine-y*sine,pivot.y+x*sine+y*cosine};
                    }
                    if(!CommitVectorShape(std::move(shape),"Transform vector object"))s.error="Could not transform the vector object.";
                    s.scaleX=s.scaleY=1;s.degrees=0;
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::EndPopup();
    }
    if (s.mode==VectorMode::Pen) {
        ImGui::SameLine();
        ImGui::BeginDisabled(s.pen.nodes.size()<2);
        if(AccessibleButton("Finish path")) FinishVectorPen(false);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Enter: open path. Click the first node to close. Escape cancels.");
    }
    if(ImGui::GetContentRegionAvail().x>230 && s.mode==VectorMode::Node){
        ImGui::SameLine();ImGui::TextDisabled("Ctrl-click path to add a node");
    }
    if(s.error){ImGui::SameLine();ImGui::TextColored(theme::Editor::TextError,"%s",s.error);}
}
}
