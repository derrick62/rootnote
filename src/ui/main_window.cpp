#include "ui/main_window.h"
#include "library/music_library.h"
#include "playback/playback_controller.h"
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSlider>
#include <QSplitter>
#include <QTableWidget>
#include <QToolBar>
#include <QVBoxLayout>

namespace Rootnote {
MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), library_(new MusicLibrary(this)), playback_(new PlaybackController(this)) { setWindowTitle("Rootnote Player"); setMinimumSize(1100,700); buildUi(); applyTheme(); library_->open(); refreshTracks(); connect(library_,&MusicLibrary::scanCompleted,this,[this](int n){statusLabel_->setText(tr("Library updated — %1 new tracks").arg(n));refreshTracks();}); }
void MainWindow::buildUi() {
 auto *root=new QWidget(this); auto *outer=new QVBoxLayout(root); outer->setContentsMargins(0,0,0,0); auto *bar=addToolBar("Rootnote"); bar->setMovable(false); bar->addAction("Scan folder",this,&MainWindow::chooseFolder); bar->addAction("Refresh",this,&MainWindow::refreshTracks);
 auto *split=new QSplitter(Qt::Horizontal,root); auto *side=new QListWidget(split); side->setObjectName("sidebar"); side->addItems({"Library","All tracks","Artists","Albums","Genres","Favorites","Playlists"}); side->setFixedWidth(190);
 auto *center=new QWidget(split); auto *cl=new QVBoxLayout(center); cl->setContentsMargins(18,16,10,10); auto *heading=new QLabel("All tracks",center); heading->setObjectName("heading"); cl->addWidget(heading); trackTable_=new QTableWidget(center); trackTable_->setColumnCount(4); trackTable_->setHorizontalHeaderLabels({"Title","Artist","Album","Length"}); trackTable_->horizontalHeader()->setStretchLastSection(true); trackTable_->setSelectionBehavior(QAbstractItemView::SelectRows); trackTable_->setEditTriggers(QAbstractItemView::NoEditTriggers); cl->addWidget(trackTable_); connect(trackTable_,&QTableWidget::cellDoubleClicked,this,[this](int r,int){trackTable_->selectRow(r);playSelected();}); split->addWidget(center);
 auto *qp=new QWidget(split); auto *ql=new QVBoxLayout(qp); auto *qt=new QLabel("Queue",qp); qt->setObjectName("sectionTitle"); ql->addWidget(qt); queue_=new QListWidget(qp); ql->addWidget(queue_); split->addWidget(qp); split->setStretchFactor(1,1); outer->addWidget(split,1);
 auto *now=new QWidget(root); now->setObjectName("nowBar"); auto *nl=new QHBoxLayout(now); nowPlaying_=new QLabel("Nothing playing",now); nl->addWidget(nowPlaying_); auto *play=new QPushButton("Play",now); nl->addWidget(play); nl->addWidget(new QPushButton("Next",now)); position_=new QSlider(Qt::Horizontal,now); nl->addWidget(position_,1); statusLabel_=new QLabel("Ready — scan a music folder to begin",now); nl->addWidget(statusLabel_); connect(play,&QPushButton::clicked,this,&MainWindow::playSelected); outer->addWidget(now); setCentralWidget(root);
}
void MainWindow::chooseFolder(){const QString folder=QFileDialog::getExistingDirectory(this,"Choose music folder");if(!folder.isEmpty()){statusLabel_->setText("Scanning…");library_->scanFolder(folder);}}
void MainWindow::refreshTracks(){const auto ts=library_->tracks();trackTable_->setRowCount(ts.size());for(int r=0;r<ts.size();++r){const auto&t=ts.at(r);trackTable_->setItem(r,0,new QTableWidgetItem(t.title));trackTable_->setItem(r,1,new QTableWidgetItem(t.artist));trackTable_->setItem(r,2,new QTableWidgetItem(t.album));trackTable_->setItem(r,3,new QTableWidgetItem("--:--"));}}
void MainWindow::playSelected(){int r=trackTable_->currentRow();auto ts=library_->tracks();if(r<0||r>=ts.size())return;playback_->setSource(QUrl::fromLocalFile(ts.at(r).path));playback_->play();nowPlaying_->setText(ts.at(r).title);queue_->addItem(ts.at(r).title);}
void MainWindow::applyTheme(){setStyleSheet("QMainWindow,QWidget{background:#17191f;color:#e9edf5} QToolBar{background:#20232b;border-bottom:1px solid #343946;padding:8px} #sidebar{background:#1d2027;border:0;padding:10px} #sidebar::item{padding:10px;border-radius:5px} #sidebar::item:selected{background:#38496e} #heading{font-size:24px;font-weight:600;padding-bottom:8px} #sectionTitle{font-size:16px;font-weight:600} QTableWidget,#queue{background:#20232b;border:1px solid #343946;border-radius:6px;gridline-color:#2b303b} QHeaderView::section{background:#292e39;color:#aeb7c8;border:0;padding:8px} QPushButton{background:#39445e;border:0;border-radius:5px;padding:8px 12px} QPushButton:hover{background:#50648f} #nowBar{background:#20232b;border-top:1px solid #343946}");}
}
