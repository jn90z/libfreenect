// SPDX-License-Identifier: Apache-2.0
#include "Acquisition.hpp"
#include "CloudView.hpp"
#include "Geometry.hpp"
#include "Session.hpp"
#include <QSlider>
#include <QSignalBlocker>
#include <functional>
#include <QTabWidget>
#include <QApplication>
#include <QMainWindow>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QTimer>
#include <QFileDialog>
#include <QMessageBox>
#include <QStatusBar>
#include <QCloseEvent>
#include <QImage>
#include <QPixmap>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QToolTip>
#include <QResizeEvent>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>

namespace {
std::filesystem::path nativePath(const QString& p){
#ifdef _WIN32
    return std::filesystem::path(p.toStdWString());
#else
    return std::filesystem::path(p.toStdString());
#endif
}
class ImagePane : public QLabel {
    QImage image_;
    std::shared_ptr<const cv::Mat> depth_;
public:
    std::function<void(int,int,std::shared_ptr<const cv::Mat>)> picked;
    explicit ImagePane(const QString& text):QLabel(text){
        setAlignment(Qt::AlignCenter);setMinimumSize(280,210);
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
        setStyleSheet("background:#111820;color:#aab9c9;border:1px solid #344352;");
    }
    void showImage(const cv::Mat& m,std::shared_ptr<const cv::Mat> depth={}){
        depth_=std::move(depth);
        if(m.empty()){clearImage();return;}
        QImage::Format format=m.channels()==1?QImage::Format_Grayscale8:QImage::Format_BGR888;
        image_=QImage(m.data,m.cols,m.rows,static_cast<qsizetype>(m.step),format).copy();
        refresh();
    }
    void clearImage(){image_=QImage();depth_.reset();clear();setText("No signal");}
    void refresh(){if(!image_.isNull())setPixmap(QPixmap::fromImage(image_).scaled(size(),Qt::KeepAspectRatio,Qt::FastTransformation));}
    void resizeEvent(QResizeEvent* e)override{QLabel::resizeEvent(e);refresh();}
    void mousePressEvent(QMouseEvent* e)override{
        if(depth_&&!image_.isNull()){
            const QSize sz=image_.size().scaled(size(),Qt::KeepAspectRatio);
            if(sz.width()>0&&sz.height()>0){
                const QPointF p=e->position()-QPointF((width()-sz.width())/2.0,(height()-sz.height())/2.0);
                if(p.x()>=0&&p.y()>=0&&p.x()<sz.width()&&p.y()<sz.height()){
                    int x=int(p.x()*depth_->cols/sz.width()),y=int(p.y()*depth_->rows/sz.height());
                    auto z=depth_->at<uint16_t>(y,x);
                    if(picked)picked(x,y,depth_);
                    setToolTip(z?QString("Depth at (%1, %2): %3 mm").arg(x).arg(y).arg(z):QString("Invalid depth"));
                    QToolTip::showText(e->globalPosition().toPoint(),toolTip(),this);
                }
            }
        }
        QLabel::mousePressEvent(e);
    }
};
class StudioWindow : public QMainWindow {
    Recorder recorder_;
    Acquisition acquisition_{recorder_};
    CloudExporter exporter_;
    QTimer timer_;
    QElapsedTimer fpsClock_;
    ImagePane *video_=nullptr,*depth_=nullptr;
    QTabWidget* tabs_=nullptr;
    CloudView* cloudView_=nullptr;
    uint64_t cloudFrame_=0;
    bool cloudFrozen_=false,rgbCloud_=false;
    std::optional<cv::Vec3d> measureA_;
    QLabel* measurement_=nullptr;
    std::shared_ptr<const cv::Mat> measureFrame_;
    CloudCalibration measureCal_;
    bool measuring_=false;
    Session session_;
    bool playback_=false,playing_=false;
    size_t playbackIndex_=0;
    QSlider* timeline_=nullptr;
    QPushButton *play_=nullptr,*openSession_=nullptr,*prev_=nullptr,*next_=nullptr;
    QComboBox* speed_=nullptr;
    QLabel* position_=nullptr;
    QElapsedTimer playbackClock_,demoClock_;
    void loadPlayback(size_t index){
        try{
            auto f=session_.load(index);playbackIndex_=index;frame_={};
            frame_.depth=std::make_shared<cv::Mat>(std::move(f.depth));
            auto v=std::make_shared<cv::Mat>(std::move(f.video));if(f.infrared)frame_.ir=v;else frame_.rgb=v;
            frame_.infrared=f.infrared;frame_.depthTime=f.depthTime;frame_.rgbTime=f.videoTime;
            frame_.calibration=session_.metadata().calibration;frame_.registration=session_.metadata().registration;
            frame_.depthFrames=frame_.videoFrames=index+1;haveFrame_=true;
            if(!measuring_)renderDepth();video_->showImage(*v);videoTitle_->setText(f.infrared?"Recorded IR":"Recorded RGB");
            if(!cloudFrozen_)updateCloud();
            QSignalBlocker block(timeline_);timeline_->setValue(int(index));
            position_->setText(QString("%1 / %2").arg(qulonglong(index+1)).arg(qulonglong(session_.size())));
            controls();
        }catch(const std::exception& e){playing_=false;status(QString::fromUtf8(e.what()));controls();}
    }
    void openPlayback(){
        QString path=QFileDialog::getExistingDirectory(this,"Open recorded session");if(path.isEmpty())return;
        try{Session candidate;candidate.open(nativePath(path));disconnectDevice();session_=std::move(candidate);playback_=true;playing_=false;
            timeline_->setRange(0,int(session_.size()-1));loadPlayback(0);
            status(session_.metadata().calibration.dx>0?"Session loaded — nominal 30 FPS":"Legacy session: calibration missing; 3D and measurements unavailable");
        }catch(const std::exception& e){status(QString::fromUtf8(e.what()));}
    }
    cv::Mat colorFor(const FrameSnapshot& f){
        if(!f.depth||!f.rgb||f.infrared)return {};
        if(playback_?session_.metadata().synthetic:synthetic_)return f.rgb->clone();
        if(!f.registration||timestampDistance(f.depthTime,f.rgbTime)>1000000)return {};
        return registerColor(*f.depth,*f.rgb,*f.registration);
    }
    void updateCloud(){cloudView_->setFrame(frame_.depth,frame_.calibration,rgbCloud_?colorFor(frame_):cv::Mat{});}
    void pick(int x,int y,std::shared_ptr<const cv::Mat> image){
        if(!measuring_||image!=measureFrame_)return;
        auto p=worldPoint(*image,measureCal_,x,y);
        if(!p){measurement_->setText("Invalid depth — select another point");return;}
        if(!measureA_){measureA_=p;measurement_->setText("Point A set — select point B");return;}
        auto delta=*p-*measureA_;
        measurement_->setText(QString("Distance: %1 mm | ΔX %2 | ΔY %3 | ΔZ %4 mm").arg(cv::norm(delta)*1000,0,'f',1).arg(delta[0]*1000,0,'f',1).arg(delta[1]*1000,0,'f',1).arg(delta[2]*1000,0,'f',1));measureA_.reset();
    }
    QLabel *videoTitle_=nullptr,*metrics_=nullptr;
    QPushButton *connect_=nullptr,*record_=nullptr,*mode_=nullptr,*snapshot_=nullptr,*cloud_=nullptr;
    QComboBox *devices_=nullptr;
    QCheckBox *cameraOnly_=nullptr;
    QSpinBox *range_=nullptr;
    QGroupBox *motor_=nullptr;
    bool running_=false,haveFrame_=false,synthetic_=false;
    uint64_t lastD_=0,lastV_=0,rateD_=0,rateV_=0;
    double dfps_=0,vfps_=0;
    FrameSnapshot frame_;
    cv::Mat gray_,colored_;
    void status(const QString& s){statusBar()->showMessage(s);}
    void controls(){
        connect_->setText(playback_?"Close session":running_?"Disconnect":"Connect");
        if(timeline_){timeline_->setEnabled(playback_);play_->setEnabled(playback_);prev_->setEnabled(playback_);next_->setEnabled(playback_);speed_->setEnabled(playback_);play_->setText(playing_?"Pause":"Play");}
        devices_->setEnabled(!running_);cameraOnly_->setEnabled(!running_);
        mode_->setEnabled(running_&&haveFrame_&&!synthetic_);
        record_->setEnabled(running_&&haveFrame_);
        snapshot_->setEnabled(haveFrame_);
        cloud_->setEnabled(haveFrame_&&frame_.calibration.dx>0&&!exporter_.busy());
        motor_->setEnabled(running_&&haveFrame_&&!cameraOnly_->isChecked()&&!synthetic_);
        record_->setText(recorder_.active()?"Stop recording":"Start recording");
    }
    void scan(){
        devices_->clear();
        try{
            int n=Acquisition::probe();
            for(int i=0;i<n;++i)devices_->addItem(QString("Kinect %1").arg(i),i);
            status(n>0?QString("%1 Kinect device(s) detected").arg(n):QString("No Kinect detected; connect sensor power and USB"));
        }catch(const std::exception& e){status(QString::fromUtf8(e.what()));}
    }
    void disconnectDevice(){
        if(running_&&!synthetic_)acquisition_.stop();
        recorder_.stop();playback_=playing_=false;running_=false;haveFrame_=false;frame_={};
        measuring_=false;measureFrame_.reset();measureA_.reset();video_->clearImage();depth_->clearImage();cloudView_->setFrame({},{});cloudFrame_=0;
        controls();
        auto error=acquisition_.error();status(error.empty()?"Disconnected":QString::fromStdString(error));
    }
    void connectDevice(){
        if(running_||playback_){disconnectDevice();return;}
        if(synthetic_){running_=true;lastD_=lastV_=0;fpsClock_.restart();controls();return;}
        if(devices_->currentIndex()<0){status("Select a detected Kinect first");return;}
        try{
            acquisition_.start(devices_->currentData().toInt(),!cameraOnly_->isChecked(),1000000);
            running_=true;haveFrame_=false;lastD_=lastV_=rateD_=rateV_=0;fpsClock_.restart();controls();status("Connecting...");
        }catch(const std::exception& e){status(QString::fromUtf8(e.what()));}
    }
    void command(char key){if(!acquisition_.command(key))status("Device command unavailable");}
    void renderDepth(){
        if(!frame_.depth||measuring_)return;
        frame_.depth->convertTo(gray_,CV_8U,255.0/range_->value());
        cv::applyColorMap(gray_,colored_,cv::COLORMAP_TURBO);
        colored_.setTo(cv::Scalar(0,0,0),*frame_.depth==0);
        depth_->showImage(colored_,frame_.depth);
    }
    void tick(){
        auto msg=exporter_.poll();if(!msg.empty())status(QString::fromStdString(msg));
        if(playback_){
            if(playing_&&playbackClock_.elapsed()>=int(1000.0/(30*speed_->currentData().toDouble()))){playbackClock_.restart();if(playbackIndex_+1<session_.size())loadPlayback(playbackIndex_+1);else playing_=false;}
            controls();return;
        }
        if(!running_){controls();return;}
        if(synthetic_){
            if(!frame_.depth){
                auto d=std::make_shared<cv::Mat>(480,640,CV_16UC1);
                auto v=std::make_shared<cv::Mat>(480,640,CV_8UC3);
                for(int y=0;y<480;++y)for(int x=0;x<640;++x){
                    d->at<uint16_t>(y,x)=uint16_t(500+x*5);
                    v->at<cv::Vec3b>(y,x)=cv::Vec3b(x%256,y%256,120);
                }
                frame_.depth=d;frame_.rgb=v;frame_.calibration={-.5,-.4,.002,.002};
            }
            if(!demoClock_.isValid())demoClock_.start();
            if(demoClock_.elapsed()<33)return;demoClock_.restart();
            ++frame_.depthFrames;++frame_.videoFrames;
            if(recorder_.active())recorder_.capture(*frame_.depth,*frame_.rgb,uint32_t(frame_.depthFrames),uint32_t(frame_.videoFrames),false);
        }else{
            auto error=acquisition_.error();if(!error.empty()){disconnectDevice();status(QString::fromStdString(error));return;}
            frame_=acquisition_.snapshot();
        }
        if(!recorder_.error().empty()){recorder_.stop();status(QString::fromStdString(recorder_.error()));}
        haveFrame_=bool(frame_.depth);
        if(!frame_.depth){if(!measuring_)depth_->clearImage();if(!cloudFrozen_)cloudView_->setFrame({},{});}
        if(tabs_->currentIndex()==1&&!cloudFrozen_&&frame_.depth&&cloudFrame_!=frame_.depthFrames){updateCloud();cloudFrame_=frame_.depthFrames;}
        if(frame_.depthFrames!=lastD_){renderDepth();lastD_=frame_.depthFrames;}
        if(frame_.videoFrames!=lastV_){
            auto v=frame_.infrared?frame_.ir:frame_.rgb;
            if(v)video_->showImage(*v);else video_->clearImage();
            lastV_=frame_.videoFrames;
        }
        videoTitle_->setText(frame_.infrared?"Infrared":"RGB camera");
        if(fpsClock_.elapsed()>=1000){
            double sec=fpsClock_.restart()/1000.0;
            dfps_=frame_.depthFrames>=rateD_?(frame_.depthFrames-rateD_)/sec:0;
            vfps_=frame_.videoFrames>=rateV_?(frame_.videoFrames-rateV_)/sec:0;
            rateD_=frame_.depthFrames;rateV_=frame_.videoFrames;
        }
        metrics_->setText(QString("Depth %1 FPS   |   Video %2 FPS   |   Written %3   |   Queue drops %4   |   Pair drops %5   |   Pool drops %6")
            .arg(dfps_,0,'f',1).arg(vfps_,0,'f',1).arg(qulonglong(recorder_.written())).arg(qulonglong(recorder_.dropped())).arg(qulonglong(frame_.pairDrops)).arg(qulonglong(frame_.poolDrops)));
        controls();
    }
    void recording(){
        try{
            if(recorder_.active()){recorder_.stop();status("Recording stopped");}
            else{
                QString parent=QFileDialog::getExistingDirectory(this,"Select recording folder");
                if(parent.isEmpty())return;
                QString folder=QDir(parent).filePath("session-"+QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss-zzz"));
                recorder_.start(nativePath(folder));
                try{writeSessionMetadata(nativePath(folder),{frame_.calibration,frame_.registration,synthetic_});}catch(...){recorder_.stop();throw;}
                status("Recording to "+folder);
            }
        }catch(const std::exception& e){status(QString::fromUtf8(e.what()));}
        controls();
    }
    void saveSnapshot(){
        QString folder=QFileDialog::getExistingDirectory(this,"Select snapshot folder");if(folder.isEmpty())return;
        try{
            auto save=[&](const QString& name,const cv::Mat& image){
                std::vector<uchar> bytes;if(!cv::imencode(".png",image,bytes))throw std::runtime_error("PNG encoding failed");
                QFile f(QDir(folder).filePath(name));if(!f.open(QIODevice::WriteOnly)||f.write(reinterpret_cast<const char*>(bytes.data()),qint64(bytes.size()))!=qint64(bytes.size()))throw std::runtime_error("Snapshot write failed");
            };
            if(frame_.depth)save("depth-mm.png",*frame_.depth);
            if(frame_.rgb)save("rgb.png",*frame_.rgb);
            if(frame_.ir)save("ir.png",*frame_.ir);
            status("Snapshots saved");
        }catch(const std::exception& e){status(QString::fromUtf8(e.what()));}
    }
    void saveCloud(){
        if(!frame_.depth)return;
        QString p=QFileDialog::getSaveFileName(this,"Export point cloud","cloud.ply","PLY point clouds (*.ply)");
        if(p.isEmpty())return;
        if(!p.endsWith(".ply",Qt::CaseInsensitive))p+=".ply";
        try{if(exporter_.start(nativePath(p),frame_.depth->clone(),frame_.calibration,rgbCloud_?colorFor(frame_):cv::Mat{}))status("Exporting point cloud...");}
        catch(const std::exception& e){status(QString::fromUtf8(e.what()));}
        controls();
    }
public:
    explicit StudioWindow(bool demo=false):synthetic_(demo){
        setWindowTitle("Kinect Studio — Kinect v1");resize(1180,720);
        auto *root=new QWidget;auto *layout=new QVBoxLayout(root);
        auto *top=new QHBoxLayout;devices_=new QComboBox;cameraOnly_=new QCheckBox("Camera only");
        auto *refresh=new QPushButton("Rescan");connect_=new QPushButton("Connect");
        top->addWidget(new QLabel("Device"));top->addWidget(devices_,1);top->addWidget(refresh);top->addWidget(cameraOnly_);top->addWidget(connect_);layout->addLayout(top);
        auto *transport=new QHBoxLayout;openSession_=new QPushButton("Open session");play_=new QPushButton("Play");prev_=new QPushButton("Previous");next_=new QPushButton("Next");timeline_=new QSlider(Qt::Horizontal);position_=new QLabel("0 / 0");speed_=new QComboBox;
        for(double s:{.25,.5,1.,2.,4.})speed_->addItem(QString::number(s)+"x",s);speed_->setCurrentIndex(2);
        transport->addWidget(openSession_);transport->addWidget(prev_);transport->addWidget(play_);transport->addWidget(next_);transport->addWidget(timeline_,1);transport->addWidget(position_);transport->addWidget(speed_);layout->addLayout(transport);
        QObject::connect(openSession_,&QPushButton::clicked,this,[this]{openPlayback();});
        QObject::connect(play_,&QPushButton::clicked,this,[this]{playing_=!playing_;playbackClock_.restart();controls();});
        QObject::connect(prev_,&QPushButton::clicked,this,[this]{playing_=false;if(playbackIndex_>0)loadPlayback(playbackIndex_-1);});
        QObject::connect(next_,&QPushButton::clicked,this,[this]{playing_=false;if(playbackIndex_+1<session_.size())loadPlayback(playbackIndex_+1);});
        QObject::connect(timeline_,&QSlider::valueChanged,this,[this](int v){if(playback_){playing_=false;loadPlayback(size_t(v));}});
        tabs_=new QTabWidget;auto *viewPage=new QWidget;auto *views=new QHBoxLayout(viewPage);
        auto *left=new QVBoxLayout;videoTitle_=new QLabel("RGB camera");video_=new ImagePane("No signal");left->addWidget(videoTitle_);left->addWidget(video_,1);views->addLayout(left,1);
        auto *right=new QVBoxLayout;right->addWidget(new QLabel("Depth map — click to measure"));depth_=new ImagePane("No signal");right->addWidget(depth_,1);views->addLayout(right,1);tabs_->addTab(viewPage,"Live cameras");
        auto *cloudPage=new QWidget;auto *cl=new QVBoxLayout(cloudPage);auto *ct=new QHBoxLayout;
        auto *stride=new QSpinBox;stride->setRange(1,8);stride->setValue(3);auto *size=new QSpinBox;size->setRange(1,5);size->setValue(2);
        auto *rgbColor=new QCheckBox("Registered RGB");ct->addWidget(rgbColor);
        auto *freeze=new QCheckBox("Freeze cloud");auto *reset=new QPushButton("Reset view");
        ct->addWidget(new QLabel("Sampling step"));ct->addWidget(stride);ct->addWidget(new QLabel("Point size"));ct->addWidget(size);ct->addWidget(freeze);ct->addStretch();ct->addWidget(reset);cl->addLayout(ct);
        cloudView_=new CloudView;cl->addWidget(cloudView_,1);tabs_->addTab(cloudPage,"3D point cloud");layout->addWidget(tabs_,1);
        QObject::connect(stride,qOverload<int>(&QSpinBox::valueChanged),cloudView_,&CloudView::setStride);
        QObject::connect(size,qOverload<int>(&QSpinBox::valueChanged),cloudView_,&CloudView::setPointSize);
        QObject::connect(reset,&QPushButton::clicked,cloudView_,&CloudView::resetView);
        QObject::connect(rgbColor,&QCheckBox::toggled,this,[this](bool on){rgbCloud_=on;cloudView_->setRgbMode(on);if(!cloudFrozen_)updateCloud();});
        QObject::connect(freeze,&QCheckBox::toggled,this,[this](bool checked){cloudFrozen_=checked;if(!checked)cloudFrame_=0;});
        QObject::connect(tabs_,&QTabWidget::currentChanged,this,[this](int i){if(i==1&&!cloudFrozen_){updateCloud();cloudFrame_=frame_.depthFrames;}});
        auto *tools=new QHBoxLayout;
        mode_=new QPushButton("RGB / IR");record_=new QPushButton("Start recording");snapshot_=new QPushButton("Save snapshots");cloud_=new QPushButton("Export PLY");
        tools->addWidget(mode_);tools->addWidget(record_);tools->addWidget(snapshot_);tools->addWidget(cloud_);
        range_=new QSpinBox;range_->setRange(500,10000);range_->setValue(4500);range_->setSingleStep(500);range_->setSuffix(" mm");tools->addWidget(new QLabel("Depth scale"));tools->addWidget(range_);layout->addLayout(tools);
        auto *measureRow=new QHBoxLayout;auto *measure=new QPushButton("Freeze / measure two points");measurement_=new QLabel("Measurement inactive");measureRow->addWidget(measure);measureRow->addWidget(measurement_,1);layout->addLayout(measureRow);
        depth_->picked=[this](int x,int y,std::shared_ptr<const cv::Mat> image){pick(x,y,std::move(image));};
        QObject::connect(measure,&QPushButton::clicked,this,[this]{
            if(measuring_){measuring_=false;measureFrame_.reset();measureA_.reset();measurement_->setText("Measurement inactive");renderDepth();return;}
            if(!frame_.depth||frame_.calibration.dx<=0){status("Calibration unavailable");return;}tabs_->setCurrentIndex(0);renderDepth();measureFrame_=frame_.depth;measureCal_=frame_.calibration;measureA_.reset();measuring_=true;measurement_->setText("Frozen depth — select point A");
        });
        motor_=new QGroupBox("Motor / LED");auto *ml=new QHBoxLayout(motor_);
        for(auto item:std::vector<std::pair<QString,char>>{{"Tilt up",'w'},{"Tilt down",'x'},{"Green",'1'},{"Red",'2'},{"Yellow",'3'}}){
            auto *b=new QPushButton(item.first);ml->addWidget(b);QObject::connect(b,&QPushButton::clicked,this,[this,item]{command(item.second);});
        }
        layout->addWidget(motor_);metrics_=new QLabel("Waiting for frames");layout->addWidget(metrics_);setCentralWidget(root);
        setStyleSheet("QMainWindow,QWidget{background:#202a35;color:#edf2f7;} QPushButton,QComboBox,QSpinBox{background:#344658;border:1px solid #52687e;border-radius:4px;padding:7px;} QPushButton:disabled{color:#82909c;background:#283440;} QGroupBox{border:1px solid #52687e;margin-top:12px;padding-top:8px;} QGroupBox::title{subcontrol-origin:margin;left:8px;}");
        QObject::connect(refresh,&QPushButton::clicked,this,[this]{if(!running_)scan();});
        QObject::connect(connect_,&QPushButton::clicked,this,[this]{connectDevice();});
        QObject::connect(mode_,&QPushButton::clicked,this,[this]{command('i');});
        QObject::connect(record_,&QPushButton::clicked,this,[this]{recording();});
        QObject::connect(snapshot_,&QPushButton::clicked,this,[this]{saveSnapshot();});
        QObject::connect(cloud_,&QPushButton::clicked,this,[this]{saveCloud();});
        QObject::connect(range_,qOverload<int>(&QSpinBox::valueChanged),this,[this](int){renderDepth();});
        QObject::connect(&timer_,&QTimer::timeout,this,[this]{tick();});
        fpsClock_.start();timer_.start(8);
        if(demo){running_=true;devices_->addItem("Synthetic demo");refresh->setEnabled(false);status("Synthetic demo — no hardware");}
        else scan();
        controls();
    }
    bool smokeCloud(){tabs_->setCurrentIndex(1);cloudView_->repaint();return cloudView_->pointCount()>0;}
    ~StudioWindow()override{timer_.stop();disconnectDevice();}
    void closeEvent(QCloseEvent* e)override{timer_.stop();disconnectDevice();e->accept();}
};
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    const bool smoke=app.arguments().contains("--smoke-test");
    StudioWindow window(smoke||app.arguments().contains("--demo"));window.show();
    if(smoke)QTimer::singleShot(400,&app,[&]{app.exit(window.smokeCloud()?0:1);});
    return app.exec();
}
