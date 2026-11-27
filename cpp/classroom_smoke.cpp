#include <QtWidgets>
#include "classroom_smoke.h"
#include "window.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <memory>

void startClassroomSmoke(Window &window,const QString &root,QApplication &app) {
    struct State { QString token,folder;QJsonArray stages;int trainBatches=0,trainEpochs=0,ptFrames=0,int8Frames=0,previewFrames=0;bool timedOut=false,finished=false; };
    auto state=std::make_shared<State>();
    state->token=QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz");
    state->folder=root+"/evidence/classroom_"+state->token;QDir().mkpath(state->folder);
    auto save=[state](const QString &status){
        QJsonObject result{{"status",status},{"timed_out",state->timedOut},{"train_batch_events",state->trainBatches},
            {"train_epoch_events",state->trainEpochs},{"pt_frame_events",state->ptFrames},{"int8_frame_events",state->int8Frames},
            {"quantization_preview_frames",state->previewFrames},{"stages",state->stages}};
        QFile file(state->folder+"/gui_pipeline.json");if(file.open(QIODevice::WriteOnly))file.write(QJsonDocument(result).toJson());
    };
    auto fail=[state,save,&app](const QString &message){if(state->finished)return;state->finished=true;save(message);app.exit(1);};
    QObject::connect(window.training,&Training::eventReceived,&window,[state](const QJsonObject &event){auto type=event.value("event").toString();if(type=="train_batch")++state->trainBatches;else if(type=="train_epoch")++state->trainEpochs;});
    QObject::connect(window.inference,&TaskPanel::eventReceived,&window,[state](const QJsonObject &e){if(e.value("event")=="frame")++state->ptFrames;});
    QObject::connect(window.quantization,&TaskPanel::eventReceived,&window,[state](const QJsonObject &e){if(e.value("event")=="frame")++state->previewFrames;});
    QObject::connect(window.int8Inference,&TaskPanel::eventReceived,&window,[state](const QJsonObject &e){if(e.value("event")=="frame")++state->int8Frames;});
    QObject::connect(window.training,&Training::completed,&window,[&,state,save,fail](int code,bool success,bool stopped){
        window.grab().save(state->folder+"/01_training.png");
        state->stages.append(QJsonObject{{"stage","training"},{"exit_code",code},{"success",success},{"stopped",stopped},
                                        {"output",window.training->run},{"metrics_rows",window.training->metrics->rowCount()},{"plot_displayed",!window.training->resultImage->fileName.isEmpty()}});
        save("training finished");
        if(!success||!state->trainBatches||!state->trainEpochs||window.training->resultImage->fileName.isEmpty()){fail("Training or live metrics failed");return;}
        QTimer::singleShot(0,&window,[&,state,fail]{
            window.tabs->setCurrentWidget(window.inference);window.inference->name->setText("gui_pt_"+state->token);
            window.inference->source->setText(root+"/datasets/bottle/images/train");
            if(!window.inference->begin())fail("PT inference could not start");
        });
    });
    QObject::connect(window.inference,&TaskPanel::completed,&window,[&,state,save,fail](bool success,bool stopped){
        window.grab().save(state->folder+"/02_pt_inference.png");
        state->stages.append(QJsonObject{{"stage","pt_inference"},{"success",success},{"stopped",stopped},
                                        {"output",window.inference->run},{"image_displayed",!window.inference->image->fileName.isEmpty()}});
        save("PT inference finished");
        if(!success||state->ptFrames<2||window.inference->image->fileName.isEmpty()){fail("PT streaming inference failed");return;}
        QTimer::singleShot(0,&window,[&,state,fail]{
            window.tabs->setCurrentWidget(window.quantization);window.quantization->name->setText("gui_int8_"+state->token);window.quantization->samples->setValue(5);
            if(!window.quantization->begin())fail("Quantization could not start");
        });
    });
    QObject::connect(window.quantization,&TaskPanel::completed,&window,[&,state,save,fail](bool success,bool stopped){
        window.grab().save(state->folder+"/03_quantization.png");
        state->stages.append(QJsonObject{{"stage","quantization"},{"success",success},{"stopped",stopped},
                                        {"output",window.quantization->run},{"image_displayed",!window.quantization->image->fileName.isEmpty()}});
        save("Quantization finished");
        if(!success||state->previewFrames<1||window.quantization->image->fileName.isEmpty()){fail("Quantization or preview failed");return;}
        QTimer::singleShot(0,&window,[&,state,fail]{
            window.tabs->setCurrentWidget(window.int8Inference);window.int8Inference->name->setText("gui_int8_predict_"+state->token);
            window.int8Inference->source->setText(root+"/datasets/bottle/images/train");
            if(!window.int8Inference->begin())fail("INT8 inference could not start");
        });
    });
    QObject::connect(window.int8Inference,&TaskPanel::completed,&window,[&,state,save,fail](bool success,bool stopped){
        window.grab().save(state->folder+"/04_int8_inference.png");
        state->stages.append(QJsonObject{{"stage","int8_inference"},{"success",success},{"stopped",stopped},
                                        {"output",window.int8Inference->run},{"image_displayed",!window.int8Inference->image->fileName.isEmpty()}});
        if(!success||state->int8Frames<2||window.int8Inference->image->fileName.isEmpty()){fail("INT8 streaming inference failed");return;}
        state->finished=true;save("passed");
        QFile latest(root+"/evidence/classroom_latest.txt");if(latest.open(QIODevice::WriteOnly))latest.write(state->folder.toUtf8());
        app.exit(0);
    });
    QTimer::singleShot(200,&window,[&,state,save,fail]{
        window.tabs->setCurrentWidget(window.training);window.training->name->setText("gui_train_"+state->token);window.training->epochs->setValue(1);window.training->imgsz->setValue(160);
        save("started");if(!window.training->startTraining())fail("Training could not start");
    });
    QTimer::singleShot(300000,&window,[&,state,fail]{
        if(state->finished)return;state->timedOut=true;window.training->stop();window.inference->stop();window.quantization->stop();window.int8Inference->stop();
        QTimer::singleShot(5000,&window,[fail]{fail("End-to-end verification timed out");});
    });
}
