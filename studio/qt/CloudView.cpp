// SPDX-License-Identifier: Apache-2.0
#include "CloudView.hpp"
#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <algorithm>
#include <cmath>
#include <limits>
CloudView::CloudView(QWidget* parent):QWidget(parent){
    setMinimumSize(320,240);setFocusPolicy(Qt::StrongFocus);
}
void CloudView::setFrame(std::shared_ptr<const cv::Mat> depth,CloudCalibration cal,const cv::Mat& color){
    depth_=std::move(depth);calibration_=cal;color_=color;dirty_=true;update();
}
void CloudView::setStride(int n){stride_=std::clamp(n,1,8);dirty_=true;update();}
void CloudView::setPointSize(int n){pointSize_=std::clamp(n,1,5);dirty_=true;update();}
void CloudView::resetView(){yaw_=pitch_=0;zoom_=1;pan_={};dirty_=true;update();}
void CloudView::resizeEvent(QResizeEvent* e){QWidget::resizeEvent(e);dirty_=true;update();}
void CloudView::mousePressEvent(QMouseEvent* e){last_=e->position();e->accept();}
void CloudView::mouseMoveEvent(QMouseEvent* e){
    auto delta=e->position()-last_;last_=e->position();
    if(e->buttons()&Qt::LeftButton){yaw_=std::remainder(yaw_+delta.x()*.008,6.283185307);pitch_=std::clamp(pitch_+delta.y()*.008,-1.55,1.55);}
    else if(e->buttons()&(Qt::RightButton|Qt::MiddleButton))pan_+=delta;
    else return;
    dirty_=true;update();e->accept();
}
void CloudView::wheelEvent(QWheelEvent* e){
    zoom_=std::clamp(zoom_*std::pow(1.15,e->angleDelta().y()/120.0),.15,8.0);
    dirty_=true;update();e->accept();
}
void CloudView::render(){
    dirty_=false;count_=0;
    const int w=std::clamp(width(),1,1600),h=std::clamp(height(),1,1200);
    if(image_.size()!=QSize(w,h))image_=QImage(w,h,QImage::Format_RGB32);
    image_.fill(qRgb(15,22,30));zbuffer_.assign(size_t(w)*h,std::numeric_limits<float>::infinity());
    if(!depth_||depth_->empty()||depth_->type()!=CV_16UC1)return;
    const auto c=calibration_;
    if(!std::isfinite(c.dx)||!std::isfinite(c.dy)||!std::isfinite(c.x0)||!std::isfinite(c.y0)||c.dx<=0||c.dy<=0)return;
    const double cy=std::cos(yaw_),sy=std::sin(yaw_),cp=std::cos(pitch_),sp=std::sin(pitch_);
    const double scale=std::min(w,h)*zoom_*.65;
    // Orbit around a fixed point two meters in front of the sensor.
    // Orthographic projection preserves relative dimensions.
    for(int y=0;y<depth_->rows;y+=stride_){
        const auto* row=depth_->ptr<uint16_t>(y);
        for(int x=0;x<depth_->cols;x+=stride_){
            const int mm=row[x];if(mm<=0||mm>=10000)continue;
            const double z=mm*.001,X=(c.x0+x*c.dx)*z,Y=(c.y0+y*c.dy)*z,Z=z-2.0;
            const double rx=cy*X+sy*Z,rz=-sy*X+cy*Z;
            const double ry=cp*Y-sp*rz,depth=sp*Y+cp*rz;
            const double sx=w*.5+pan_.x()*w/std::max(1,width())+rx*scale;
            const double sy2=h*.5+pan_.y()*h/std::max(1,height())+ry*scale;
            if(!std::isfinite(sx)||!std::isfinite(sy2)||sx<-5||sy2<-5||sx>=w+5||sy2>=h+5)continue;
            int px=int(sx),py=int(sy2);++count_;
            double t=std::clamp(z/5.0,0.0,1.0);
            QRgb color=qRgb(int(50+205*t),int(205-95*t),int(245-180*t));
            if(rgbMode_&&!color_.empty()){auto bgr=color_.at<cv::Vec3b>(y,x);color=qRgb(bgr[2],bgr[1],bgr[0]);}
            for(int dy=0;dy<pointSize_;++dy)for(int dx=0;dx<pointSize_;++dx){
                int ix=px+dx,iy=py+dy;if(ix<0||ix>=w||iy<0||iy>=h)continue;
                size_t i=size_t(iy)*w+ix;
                if(depth<zbuffer_[i]){zbuffer_[i]=float(depth);reinterpret_cast<QRgb*>(image_.scanLine(iy))[ix]=color;}
            }
        }
    }
}
void CloudView::paintEvent(QPaintEvent*){
    if(dirty_)render();
    QPainter p(this);p.drawImage(rect(),image_);
    p.setPen(QColor(210,225,240));
    p.drawText(12,22,QString("Visible samples: %1 | %2").arg(qulonglong(count_)).arg(rgbMode_&&!color_.empty()?"registered RGB":"depth-colored"));
    p.drawText(12,height()-12,"Left drag: orbit | Right drag: pan | Wheel: zoom");
    if(!depth_)p.drawText(rect(),Qt::AlignCenter,"No depth signal");
}
