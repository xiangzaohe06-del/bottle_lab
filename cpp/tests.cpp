#include "window.h"
#include "labels.h"
#include <QtTest>
#include <QtWidgets>
#include <QTemporaryDir>
#include <cmath>

class NativeTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        int id=QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR","C:/Windows")+"/Fonts/msyh.ttc");
        auto families=QFontDatabase::applicationFontFamilies(id);
        if (!families.isEmpty()) QApplication::setFont(QFont(families.first(),10));
    }
    void labelRoundtrip() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        QString path=temp.filePath("test.txt");
        QList<QRectF> boxes={QRectF(10,20,30,40),QRectF(90,50,10,50)};
        writeLabels(path,boxes,QSizeF(100,100)); auto restored=readLabels(path,QSizeF(100,100));
        QCOMPARE(restored.size(),boxes.size());
        for (int i=0;i<boxes.size();++i) {
            QVERIFY(std::abs(restored[i].x()-boxes[i].x())<1e-5);
            QVERIFY(std::abs(restored[i].width()-boxes[i].width())<1e-5);
        }
        writeLabels(path,{},QSizeF(100,100)); QVERIFY(readLabels(path,QSizeF(100,100)).isEmpty());
    }
    void invalidLabels() {
        QTemporaryDir temp;
        for (auto text:{"1 .5 .5 .2 .2","0 nan .5 .2 .2","0 .9 .5 .8 .2","0 .5 .5 0 .2","bad"}) {
            QFile f(temp.filePath("bad.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(text); f.close();
            QVERIFY_EXCEPTION_THROWN(readLabels(f.fileName(),QSizeF(100,100)),std::runtime_error);
        }
    }
    void pathsAndClipping() {
        QTemporaryDir temp;
        QCOMPARE(labelPath(temp.filePath("images/train/a.jpg")),temp.filePath("labels/train/a.txt"));
        QCOMPARE(labelPath(temp.filePath("a.png")),temp.filePath("labels/a.txt"));
        QString path=temp.filePath("clipped.txt");
        writeLabels(path,{QRectF(-10,-10,30,30)},QSizeF(100,100));
        QCOMPARE(readLabels(path,QSizeF(100,100)).first(),QRectF(0,0,20,20));
    }
    void readOnlyPreviewZoomPan() {
        Canvas canvas; canvas.resize(700,500);
        QPixmap image(400,300); image.fill(Qt::white); canvas.load(image,{QRectF(50,50,100,130)});
        canvas.show(); QTest::qWait(50); canvas.fit();
        BoxItem *box=nullptr;
        for (auto *item:canvas.scene()->items()) if (item->type()==BoxItem::Type) box=static_cast<BoxItem*>(item);
        QVERIFY(box); auto before=box->mapRectToScene(box->rect());
        QPoint center=canvas.mapFromScene(before.center());
        QTest::mousePress(canvas.viewport(),Qt::LeftButton,Qt::NoModifier,center);
        QTest::mouseMove(canvas.viewport(),center+QPoint(20,20),20);
        QTest::mouseRelease(canvas.viewport(),Qt::LeftButton,Qt::NoModifier,center+QPoint(20,20));
        QCOMPARE(box->mapRectToScene(box->rect()),before);
        double scale=canvas.transform().m11();
        QWheelEvent wheel(QPointF(200,150),QPointF(200,150),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(canvas.viewport(),&wheel); QVERIFY(canvas.transform().m11()>scale);
        canvas.scale(3,3); canvas.horizontalScrollBar()->setValue(canvas.horizontalScrollBar()->maximum()/2);
        int scroll=canvas.horizontalScrollBar()->value();
        QTest::mousePress(canvas.viewport(),Qt::MiddleButton,Qt::NoModifier,QPoint(200,150));
        QTest::mouseMove(canvas.viewport(),QPoint(230,150),20);
        QTest::mouseRelease(canvas.viewport(),Qt::MiddleButton,Qt::NoModifier,QPoint(230,150));
        QVERIFY(canvas.horizontalScrollBar()->value()!=scroll);
        QTest::keyClick(&canvas,Qt::Key_Delete); QCOMPARE(canvas.boxes().size(),1);
    }
    void labelmeSyncAndPreserveOnError() {
        QTemporaryDir temp;
        QPixmap image(100,100); image.fill(Qt::white);
        QVERIFY(image.save(temp.filePath("a.png"))); QVERIFY(image.save(temp.filePath("b.png")));
        const auto root=qEnvironmentVariable("BOTTLE_TEST_ROOT"); QVERIFY(!root.isEmpty());
        Annotation editor(root); editor.labelmePython->setText(qEnvironmentVariable("BOTTLE_TEST_PYTHON"));
        QVERIFY(editor.openFolder(temp.path()));
        writeLabels(labelPath(temp.filePath("a.png")),{QRectF(1,2,3,4)},QSizeF(100,100));
        QFile json(temp.filePath("a.json")); QVERIFY(json.open(QIODevice::WriteOnly));
        json.write(R"({"imagePath":"a.png","imageWidth":100,"imageHeight":100,"shapes":[{"label":"bottle","shape_type":"rectangle","points":[[10,20],[40,60]]}]})"); json.close();
        QSignalSpy exported(&editor,&Annotation::exported); QVERIFY(editor.syncLabels());
        QTRY_COMPARE_WITH_TIMEOUT(exported.count(),1,10000); QVERIFY(exported.last()[0].toBool());
        QCOMPARE(editor.canvas->boxes().first(),QRectF(10,20,30,40));
        QCOMPARE(readLabels(labelPath(temp.filePath("a.png")),QSizeF(100,100)).first(),QRectF(10,20,30,40));
        QVERIFY(json.open(QIODevice::WriteOnly|QIODevice::Truncate)); json.write("{bad"); json.close();
        QVERIFY(editor.syncLabels()); QTRY_COMPARE_WITH_TIMEOUT(exported.count(),2,10000); QVERIFY(!exported.last()[0].toBool());
        QCOMPARE(readLabels(labelPath(temp.filePath("a.png")),QSizeF(100,100)).first(),QRectF(10,20,30,40));
    }
    void labelmeMissingEnvironment() {
        QTemporaryDir temp; QPixmap image(100,100); image.fill(Qt::white); QVERIFY(image.save(temp.filePath("a.png")));
        Annotation editor(qEnvironmentVariable("BOTTLE_TEST_ROOT")); QVERIFY(editor.openFolder(temp.path()));
        editor.labelmePython->setText(temp.filePath("missing_python.exe"));
        QSignalSpy exported(&editor,&Annotation::exported); QVERIFY(editor.launchLabelme());
        QTRY_COMPARE_WITH_TIMEOUT(exported.count(),1,5000); QVERIFY(!exported.last()[0].toBool()); QVERIFY(!editor.running());
    }
    void autoSyncAfterAnnotationProcessExit() {
        QTemporaryDir temp; QPixmap image(100,100); image.fill(Qt::white); QVERIFY(image.save(temp.filePath("a.png")));
        QFile json(temp.filePath("a.json")); QVERIFY(json.open(QIODevice::WriteOnly));
        json.write(R"({"imagePath":"a.png","imageWidth":100,"imageHeight":100,"shapes":[{"label":"bottle","shape_type":"rectangle","points":[[10,20],[40,60]]}]})"); json.close();
        Annotation editor(qEnvironmentVariable("BOTTLE_TEST_ROOT")); QVERIFY(editor.openFolder(temp.path()));
        auto python=qEnvironmentVariable("BOTTLE_TEST_PYTHON"); editor.labelmePython->setText(python);
        QSignalSpy exported(&editor,&Annotation::exported);
        // Simulate normal external-app exit; conversion itself uses the real bridge.
        editor.labelme.start(python,{"-c","pass"});
        QTRY_COMPARE_WITH_TIMEOUT(exported.count(),1,10000); QVERIFY(exported.last()[0].toBool());
        QCOMPARE(editor.canvas->boxes().first(),QRectF(10,20,30,40));
        editor.canAnnotate=[] {return false;}; QVERIFY(!editor.launchLabelme()); QVERIFY(!editor.syncLabels());
    }
    void processLogsFailureStop() {
        const auto python=qEnvironmentVariable("BOTTLE_TEST_PYTHON"); QVERIFY2(!python.isEmpty(),"Set BOTTLE_TEST_PYTHON");
        QTemporaryDir temp; Training training(temp.path());
        QSignalSpy completed(&training,&Training::completed);
        training.startCommand(python,{"-u","-c","print('测试日志',flush=True)"});
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(),1,10000);
        QVERIFY(completed.last()[1].toBool()); QVERIFY(training.log->toPlainText().contains("测试日志"));
        training.startCommand(python,{"-c","raise RuntimeError('test failure')"});
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(),2,10000); QVERIFY(!completed.last()[1].toBool());
        training.startCommand(python,{"-u","-c","import time; print('running',flush=True); time.sleep(30)"});
        QTRY_VERIFY_WITH_TIMEOUT(training.process.state()==QProcess::Running,5000);
        training.stop(); QTRY_COMPARE_WITH_TIMEOUT(completed.count(),3,6000);
        QVERIFY(completed.last()[2].toBool()); QVERIFY(!training.running());
    }
    void failedToStart() {
        QTemporaryDir temp; Training training(temp.path()); QSignalSpy done(&training,&Training::completed);
        training.startCommand(temp.filePath("missing_python.exe"),{});
        QTRY_COMPARE_WITH_TIMEOUT(done.count(),1,5000); QVERIFY(!done.first()[1].toBool());
        QVERIFY(training.state->text().contains("训练失败"));
    }
    void ipcFragmentsAndValidation() {
        EventStream stream;
        QVERIFY(stream.feed("noise\n@@BOTTLE_EV").isEmpty());
        QVERIFY(stream.feed("ENT@@{\"protocol\":1,\"event\":\"frame\",\"label\":\"瓶").isEmpty());
        auto messages=stream.feed("子\"}\nordinary log\n");
        QCOMPARE(messages.size(),1);QCOMPARE(messages.first().value("label").toString(),QString("瓶子"));
        QCOMPARE(stream.feed("@@BOTTLE_EVENT@@{bad}\n").first().value("event").toString(),QString("protocol_error"));
        QCOMPARE(stream.feed("@@BOTTLE_EVENT@@{\"protocol\":2,\"event\":\"done\"}\n").first().value("event").toString(),QString("protocol_error"));
        QVERIFY(!stream.feed(QString(1024*1024+1,'x')).isEmpty());
    }
    void structuredInferenceResults() {
        QTemporaryDir temp;QPixmap picture(80,60);picture.fill(Qt::white);auto imagePath=temp.filePath("图片.png");QVERIFY(picture.save(imagePath));
        TaskPanel panel(qEnvironmentVariable("BOTTLE_TEST_ROOT"),TaskPanel::Inference);QSignalSpy done(&panel,&TaskPanel::completed);QSignalSpy event(&panel,&TaskPanel::eventReceived);
        const QString code=R"(import sys,json,os,time
prefix='@@BOTTLE_EVENT@@'
frame={'protocol':1,'event':'frame','index':1,'total':1,'image':sys.argv[1],'detections':[{'label':'bottle','confidence':.8,'xyxy':[1,2,20,30]}],'inference_ms':2,'end_to_end_ms':3}
value=(prefix+json.dumps(frame,ensure_ascii=False)+'\n').encode('utf-8')
split=value.index('图'.encode())+1
os.write(1,value[:split]);time.sleep(.05);os.write(1,value[split:])
print(prefix+json.dumps({'protocol':1,'event':'done','frames':1,'detections':1,'mean_inference_ms':2}),flush=True)
)";
        panel.startCommand(qEnvironmentVariable("BOTTLE_TEST_PYTHON"),{"-u","-c",code,imagePath});
        QTRY_COMPARE_WITH_TIMEOUT(done.count(),1,10000);QVERIFY(done.first()[0].toBool());QCOMPARE(event.count(),2);
        QCOMPARE(panel.detections->rowCount(),1);QCOMPARE(panel.detections->item(0,0)->text(),QString("bottle"));QCOMPARE(panel.image->fileName,imagePath);
        QCOMPARE(panel.progress->value(),100);
    }
    void inferenceRequiresCompletionEvent() {
        TaskPanel panel(qEnvironmentVariable("BOTTLE_TEST_ROOT"),TaskPanel::Inference);QSignalSpy done(&panel,&TaskPanel::completed);
        panel.startCommand(qEnvironmentVariable("BOTTLE_TEST_PYTHON"),{"-c","print('ordinary log')"});
        QTRY_COMPARE_WITH_TIMEOUT(done.count(),1,10000);QVERIFY(!done.first()[0].toBool());
        panel.startCommand("does-not-exist-python.exe",{});
        QTRY_COMPARE_WITH_TIMEOUT(done.count(),2,5000);QVERIFY(!done.last()[0].toBool());
    }
    void liveTrainingMetrics() {
        QTemporaryDir temp;QPixmap picture(80,60);picture.fill(Qt::white);auto imagePath=temp.filePath("curve.png");QVERIFY(picture.save(imagePath));
        Training training(qEnvironmentVariable("BOTTLE_TEST_ROOT"));QSignalSpy done(&training,&Training::completed);
        const QString code=R"(import sys,json
p='@@BOTTLE_EVENT@@'
for value in [
{'event':'train_batch','epoch':1,'epochs':1,'batch':1,'batches':2,'losses':{'box_loss':1.2,'cls_loss':.8,'dfl_loss':.3}},
{'event':'train_epoch','epoch':1,'epochs':1,'metrics':{'metrics/precision(B)':.5,'metrics/recall(B)':.6,'metrics/mAP50(B)':.4}},
{'event':'done','image':sys.argv[1]}]:
 value['protocol']=1;print(p+json.dumps(value),flush=True)
)";
        training.startCommand(qEnvironmentVariable("BOTTLE_TEST_PYTHON"),{"-u","-c",code,imagePath},true);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(),1,10000);QVERIFY(done.first()[1].toBool());QCOMPARE(training.metrics->rowCount(),1);
        QCOMPARE(training.metrics->item(0,1)->text(),QString("1.2000"));QCOMPARE(training.metrics->item(0,5)->text(),QString("0.4000"));QCOMPARE(training.resultImage->fileName,imagePath);
    }
};
QTEST_MAIN(NativeTests)
#include "tests.moc"
