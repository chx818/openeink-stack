#if EINK_S3_WEB
#include "management.h"
#include "gallery.h"
#include "management_page.h"
#include "field_layout.h"
#include "psram_json.h"
#include <LittleFS.h>
#include <memory>
#include <mbedtls/base64.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Update.h>
#include <esp_random.h>

namespace {
WebServer server(80);
SemaphoreHandle_t lock;
String password, csrf, snapshot = "{}", operation;
gallery::Buffer pictureStage(nullptr,free);
size_t pictureReceived=0;
bool pictureComplete=false;
ManagementCommand pending;
String fieldRequest,fieldResult;
uint32_t operationId=0;
// Copies in PSRAM keep bitmaps out of periodic /api/state responses.
struct LineView {
    char id[65], version[180], layout[m3lines::MaxLayout+1];
    unsigned width;
    bool live,canvas;
    uint8_t base[1728],weather[510];
};
constexpr size_t LineSlots=16;
LineView *lineViews=nullptr;
bool queued = false, busy = false;
bool otaAllowed = false, otaStarted = false, otaReady = false;
bool otaBusyRejected = false, otaAcquired = false;

bool authenticated() {
    return server.authenticate([](HTTPAuthMethod mode, String user, String[]) -> String * {
        return mode == DIGEST_AUTH && user == "admin" ? new String(password) : nullptr;
    });
}

bool authorize() {
    if (authenticated()) return true;
    server.requestAuthentication(DIGEST_AUTH, "Eink Gateway");
    return false;
}

void reply(int code, const String &json) {
    server.sendHeader("Cache-Control", "no-store");
    server.send(code, "application/json", json);
}

void status() {
    if (!authorize()) return;
    PsramJsonAllocator memory;
    JsonDocument data(&memory);
    xSemaphoreTake(lock, portMAX_DELAY);
    deserializeJson(data, snapshot);
    data["operation"] = operation;
    data["operation_id"]=operationId;
    data["busy"] = busy;
    xSemaphoreGive(lock);
    data["csrf"] = csrf;
    String output;
    serializeJson(data, output);
    reply(200, output);
}

// Return both sizes for each requested BMP code point. Fixed-length records
// let the browser distinguish a missing glyph from an incomplete HTTP body.
void getGlyphs(){
    if(!authorize())return;
    const String codes=server.arg("plain");
    if(!codes.length() || codes.length()%4 || codes.length()>1024 ||
       strspn(codes.c_str(),"0123456789abcdef")!=codes.length())
        return reply(400,"{}");
    const size_t bytes=codes.length()/4*62;
    std::unique_ptr<uint8_t,decltype(&free)> data(static_cast<uint8_t*>(ps_calloc(1,bytes)),free);
    if(!data)return reply(503,"{}");
    auto out=data.get();
    for(unsigned i=0;i<codes.length();i+=4){
        const unsigned cp=strtoul(codes.substring(i,i+4).c_str(),nullptr,16);
        for(unsigned size:{12u,16u}){
            const auto *g=m3lines::glyph(cp,size);
            if(g)memcpy(out,g,3+size*2);
            out+=3+size*2;
        }
    }
    server.sendHeader("Cache-Control","no-store");
    server.send_P(200,"application/octet-stream",reinterpret_cast<const char*>(data.get()),bytes);
}

void getCanvasDraft(){
    if(!authorize())return;
    const String id=server.arg("id");
    PsramJsonAllocator memory;
    JsonDocument data(&memory);
    xSemaphoreTake(lock,portMAX_DELAY);
    const auto err=deserializeJson(data,snapshot);
    xSemaphoreGive(lock);
    if(err)return reply(503,"{}");
    String key;
    for(JsonObjectConst d:data["displays"].as<JsonArrayConst>())
        if(d["id"]==id && d["tag_clock"]==true){
            key=server.hasArg("previous_id")?formerCanvasKey(server.arg("previous_id"),d["address"].as<String>()):
                d["draft_key"].as<String>();
            break;
        }
    data.clear();
    if(!readCanvasDraft(key,server.arg("staged")=="1",data))return reply(404,"{}");
    String output;
    serializeJson(data,output);
    reply(200,output);
}

void getClockLines() {
    if (!authorize()) return;
    String id=server.arg("id");
    std::unique_ptr<LineView,decltype(&free)> view(static_cast<LineView *>(ps_calloc(1,sizeof(LineView))),free);
    if (!view || !lineViews) return reply(503,R"({"error":"预览内存不足"})");
    xSemaphoreTake(lock,portMAX_DELAY);
    for (size_t i=0;i<LineSlots;++i) {
        if (id==lineViews[i].id && lineViews[i].version[0]) { *view=lineViews[i];break; }
    }
    xSemaphoreGive(lock);
    if (!view->version[0]) return reply(409,R"({"error":"缺少已核对的卡片，请重新读取屏幕"})");
    const bool legacy=server.uri()=="/api/clock/lines";
    if(legacy && (view->canvas || view->width!=212 || !strstr(view->layout,"\"rows\"") || strstr(view->layout,"\"width\"")))return reply(409,R"({"error":"请打开模板编辑器"})");
    PsramJsonAllocator memory;
    JsonDocument data(&memory);
    if (deserializeJson(data,view->layout)) return reply(500,R"({"error":"无法读取排版"})");
    data["version"]=view->version;
    const auto encode=[&](const char *key,uint8_t *buf,size_t count){
        size_t n=0;
        std::unique_ptr<unsigned char[]> out(new(std::nothrow) unsigned char[2305]);
        if(!out || mbedtls_base64_encode(out.get(),2305,&n,buf,count))return false;
        data[key]=reinterpret_cast<const char*>(out.get());
        return !data.overflowed();
    };
    if(!legacy)data["width"]=view->width;
    if(!view->canvas && view->width!=400 && !encode("base",view->base+(legacy?360:0),legacy?900:view->width==212?1264:1728))
        return reply(503,R"({"error":"预览内存不足"})");
    if (!legacy && view->live && !encode("weather",view->weather,view->width==212?360:510))
        return reply(503,R"({"error":"天气图像编码失败"})");
    String result;
    serializeJson(data,result);
    reply(200,result);
}

// Library entries contain the layout only. Baselines, grants and refresh
// state belong to individual displays and never travel with a template.
void templates() {
    if (!authorize()) return;
    const bool write=server.method()==HTTP_POST;
    if (write && server.header("X-Eink-CSRF")!=csrf) return reply(403,R"({"error":"请刷新网页后再保存"})");
    const String key=server.arg("width");
    if(key!="212" && key!="250" && key!="400")return reply(400,R"({"error":"不支持的尺寸"})");
    const unsigned width=key.toInt();
    const String dir="/templates-"+key;
    PsramJsonAllocator memory;
    JsonDocument doc(&memory);
    if (!write && !server.hasArg("name")) {
        auto names=doc["names"].to<JsonArray>();
        if(LittleFS.exists(dir)) {
            auto folder=LittleFS.open(dir);
            if(!folder || !folder.isDirectory())return reply(500,R"({"error":"无法打开模板库"})");
            for(auto f=folder.openNextFile();f;f=folder.openNextFile()){
                String name=f.name();
                if(!f.isDirectory() && name.endsWith(".json"))names.add(name.substring(0,name.length()-5));
            }
        }
        String body;
        if(doc.overflowed() || serializeJson(doc,body)!=measureJson(doc))return reply(503,R"({"error":"模板列表读取失败"})");
        return reply(200,body);
    }
    if(write && (server.arg("plain").length()>m3lines::MaxLayout+256 || deserializeJson(doc,server.arg("plain"))))
        return reply(400,R"({"error":"模板数据无效"})");
    const String name=write?doc["name"].as<String>():server.arg("name");
    if((write && (!doc["name"].is<const char*>() || doc["name"].as<JsonString>().size()!=name.length())) ||
       !name.length() || name.length()>72 || name.startsWith(" ") || name.endsWith(" ") ||
       name=="." || name==".." || name.indexOf('/')>=0 || name.indexOf('\\')>=0)
        return reply(400,R"({"error":"名称限 72 字节，不能含路径或首尾空格"})");
    for(size_t i=0;i<name.length();i++) if((uint8_t)name[i]<32)return reply(400,R"({"error":"名称不能含控制字符"})");
    const String path=dir+"/"+name+".json";
    const bool exists=LittleFS.exists(path);
    if(!write || doc["action"]=="delete"){
        if(!exists)return reply(404,R"({"error":"模板已移除，请重新打开列表"})");
        if(write) {
            if(!LittleFS.remove(path))return reply(500,R"({"error":"删除失败"})");
            return reply(200,R"({"ok":true})");
        }
        auto f=LittleFS.open(path,"r");
        if(!f || !f.size() || f.size()>m3lines::MaxLayout)return reply(500,R"({"error":"模板文件异常"})");
        return reply(200,f.readString());
    }
    if(doc["action"]!="save")return reply(400,R"({"error":"未知模板操作"})");
    if(exists && doc["overwrite"]!=true)return reply(409,R"({"error":"已有同名模板"})");
    auto cfg=doc["config"].as<JsonObject>();
    const auto &c=width==250?screen::high:screen::low;
    std::unique_ptr<uint8_t,decltype(&free)> buf(static_cast<uint8_t*>(ps_malloc(width==400?30000:8144)),free);
    if(!buf)return reply(503,R"({"error":"模板校验内存不足"})");
    int8_t sources[5];
    if(!cfg || measureJson(cfg)>m3lines::MaxLayout || !fields::fits(cfg) ||
       !(cfg["elements"].is<JsonArray>()?screen::frame(cfg,buf.get(),width):
          width!=400 && screen::clock(c,cfg,c.initial,buf.get(),sources)))
        return reply(422,R"({"error":"请检查分辨率、字形、字段长度和组件位置"})");
    String body;
    if(serializeJson(cfg,body)!=measureJson(cfg))return reply(503,R"({"error":"无法生成模板"})");
    if(!LittleFS.exists(dir) && !LittleFS.mkdir(dir))return reply(500,R"({"error":"无法创建模板库"})");
    const char *temp="/template.next";
    auto f=LittleFS.open(temp,"w");
    const bool ok=f && f.print(body)==body.length();
    f.close();
    f=LittleFS.open(temp,"r");
    const bool checked=ok && f && f.size()==body.length() && f.readString()==body;
    f.close();
    if(!checked || !LittleFS.rename(temp,path)){
        LittleFS.remove(temp);
        return reply(500,R"({"error":"保存失败，请检查网关存储空间"})");
    }
    reply(200,R"({"ok":true})");
}

void localFields(){
    if(!authorize())return;
    const bool write=server.method()==HTTP_POST;
    if(write && server.header("X-Eink-CSRF")!=csrf)return reply(403,R"({"error":"请刷新页面"})");
    PsramJsonAllocator memory;
    JsonDocument doc(&memory),input(&memory);
    if(LittleFS.exists(LocalFieldFile)){
        auto file=LittleFS.open(LocalFieldFile,"r");
        if(!file || file.size()>16384 || deserializeJson(doc,file) || !doc.is<JsonObject>())
            return reply(500,R"({"error":"本机字段文件异常，未覆盖"})");
    }else doc.to<JsonObject>();
    if(write){
        if(server.arg("plain").length()>2048 || deserializeJson(input,server.arg("plain")))
            return reply(400,R"({"error":"字段数据无效"})");
        const String key=input["id"] | "";
        if(!m3lines::namedLocal(key.c_str()))return reply(400,R"({"error":"字段 ID 无效"})");
        const bool exists=!doc[key].isNull();
        if(input["action"]=="delete")doc.remove(key);
        else{
            if((input["action"]=="create" && exists) || (input["action"]=="update" && !exists))
                return reply(409,R"({"error":"字段已重名或被删除，请重新读取"})");
            const auto v=input["value"].as<JsonString>(),purpose=input["purpose"].as<JsonString>();
            const unsigned maxChars=input["max_chars"]|0u;
            if((input["action"]!="create" && input["action"]!="update") ||
               !purpose.c_str() || !purpose.size() || purpose.size()>320 || !maxChars || maxChars>80 ||
               !v.c_str() || v.size()>256)return reply(422,R"({"error":"请检查用途、内容与字数上限"})");
            unsigned count=0;
            for(size_t i=0;i<v.size();i++){
                const auto c=uint8_t(v.c_str()[i]);
                if(c<32 || c==127 || ((c&192)!=128 && ++count>maxChars))
                    return reply(422,R"({"error":"限单行，内容不能超过字段字数上限"})");
            }
            auto item=doc[key].to<JsonObject>();
            item["purpose"]=purpose;item["value"]=v;item["max_chars"]=maxChars;
        }
    }
    String body;
    if(doc.overflowed() || measureJson(doc)>16384 || serializeJson(doc,body)!=measureJson(doc))
        return reply(507,R"({"error":"本机字段存储空间不足"})");
    if(write){
        const char *temp="/local-fields.next";
        auto file=LittleFS.open(temp,"w");
        const bool ok=file && file.print(body)==body.length();
        file.close();
        file=LittleFS.open(temp,"r");
        const bool checked=ok && file && file.readString()==body;
        file.close();
        if(!checked || !LittleFS.rename(temp,LocalFieldFile)){
            LittleFS.remove(temp);
            return reply(500,R"({"error":"字段保存失败"})");
        }
    }
    reply(200,body);
}

void submit() {
    if (!authorize()) return;
    if (server.header("X-Eink-CSRF") != csrf) {
        reply(403, R"({"error":"Request rejected"})");
        return;
    }
    if (server.arg("plain").length() > m3lines::MaxLayout + 1024) {
        reply(413, R"({"error":"Payload too large"})");
        return;
    }
    PsramJsonAllocator memory;
    JsonDocument data(&memory);
    if (deserializeJson(data, server.arg("plain"))) {
        reply(400, R"({"error":"Invalid JSON"})");
        return;
    }
    const auto action = data["action"] | "";
    const auto id = data["id"] | "";
    const auto address = data["address"] | "";
    const auto kind = data["kind"] | "";
    ManagementCommand next;
    const auto previous=data["previous_id"] | "";
    if(strlen(previous)>=sizeof next.previousId)return reply(400,R"({"error":"原屏幕 ID 无效"})");
    strlcpy(next.previousId,previous,sizeof next.previousId);
    if (strlen(action) >= sizeof(next.action) || strlen(id) >= sizeof(next.id) ||
        strlen(address) >= sizeof(next.address) || strlen(kind) >= sizeof(next.kind)) {
        reply(400, R"({"error":"Field too long"})");
        return;
    }
    strlcpy(next.action, action, sizeof(next.action));
    strlcpy(next.id, id, sizeof(next.id));
    strlcpy(next.address, address, sizeof(next.address));
    strlcpy(next.kind, kind, sizeof(next.kind));
    if(data["action"]=="share_preview" && !data["enabled"].is<bool>())
        return reply(400,R"({"error":"请明确选择是否共享"})");
    next.dynamicPreview=data["dynamic_preview"]==true;
    next.enabled = data["enabled"] | true;
    next.preferFlash = data["prefer_flash"] | true;
    next.tagClock = data["tag_clock"] | false;
    next.localOnly = data["local_only"] | false;
    next.remoteManaged = !next.localOnly || (data["remote_managed"] | false);
    next.clockSnapshot = data["clock_snapshot"] | "";
    next.takeLocal=data["take_local"]==true;
    next.restoreClassic=data["restore_classic"]==true;
    if(!data["force_template"].isNull()){
        if(!data["force_template"].is<bool>() || (data["action"]!="layout" && data["action"]!="canvas") ||
           !data["expected_canvas_crc"].is<uint32_t>() || !next.address[0])
            return reply(400,R"({"error":"强制应用需要目标地址和原画布校验值"})");
        next.forceTemplate=data["force_template"].as<bool>();
        next.expectedCanvasCrc=data["expected_canvas_crc"].as<uint32_t>();
    }
    next.lineVersion=data["line_version"] | "";
    if ((data["action"]=="picture" || data["action"]=="gallery" || data["action"]=="match_canvas" || data["action"]=="clock_lines" || data["action"]=="layout" || data["action"]=="canvas") && (!data["line_crc"].is<uint32_t>() ||
        next.lineVersion.isEmpty() || !data["config"].is<JsonObject>())) {
        reply(400,R"({"error":"缺少排版数据或预览校验值"})");
        return;
    }
    next.lineCrc=data["line_crc"] | 0u;
    if (data["config"].is<JsonObject>()) serializeJson(data["config"], next.clockConfig);
    const bool frame=data["action"]=="picture" || (data["action"]=="gallery" && data["config"]["op"]=="push");
    if(frame && (!pictureComplete || !gallery::valid(pictureStage.get(),next.lineCrc)))
        return reply(409,R"({"error":"临时点阵已变化，请重新发送"})");
    next.pollSeconds = data["poll_seconds"] | 30;
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool available = !busy;
    if (available) {
        ++operationId;
        if(frame){
            next.picture.reset(pictureStage.release(),free);
            pictureComplete=false;pictureReceived=0;
        }
        pending = next;
        queued = busy = true;
        operation = "等待网关执行";
    }
    xSemaphoreGive(lock);
    if (available) reply(202, String(R"({"ok":true,"operation_id":)")+operationId+"}");
    else reply(409, R"({"error":"网关正在执行上一项操作"})");
}

void otaUpload() {
    auto &upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
        otaAllowed = false;
        otaBusyRejected = false;
        otaAcquired = false;
        otaStarted = false;
        otaReady = false;
        if (server.header("X-Eink-CSRF") != csrf) return;
        if (!authenticated()) return;
        xSemaphoreTake(lock, portMAX_DELAY);
        const bool available = !busy;
        if (available) {
            busy = true;
            operation = "正在验证固件";
        }
        xSemaphoreGive(lock);
        if (!available) {
            otaBusyRejected = true;
            return;
        }
        otaAcquired = true;
        otaAllowed = true;
        otaStarted = Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (otaStarted && upload.status == UPLOAD_FILE_WRITE) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Update.abort();
            otaStarted = false;
        }
    } else if (otaStarted && upload.status == UPLOAD_FILE_END) {
        otaReady = Update.end(true);
        otaStarted = false;
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (otaStarted) {
            Update.abort();
            otaStarted = false;
        }
        if (otaAcquired) {
            otaAcquired = false;
            otaAllowed = false;
            otaReady = false;
            finishManagement("固件上传中断");
        }
    }
}

void otaComplete() {
    // The multipart handler verified the Digest and CSRF headers before writing.
    if (otaBusyRejected) {
        otaBusyRejected = false;
        reply(409, R"({"error":"网关正在执行上一项操作"})");
        return;
    }
    if (!otaAllowed) {
        if (server.header("X-Eink-CSRF") == csrf) {
            server.requestAuthentication(DIGEST_AUTH, "Eink Gateway");
            return;
        }
        reply(403, R"({"error":"OTA request rejected"})");
        return;
    }
    if (!otaReady) {
        if (otaAcquired) {
            otaAcquired = false;
            finishManagement("固件镜像无效");
        }
        reply(400, R"({"error":"Invalid firmware image"})");
        return;
    }
    otaAcquired = false;
    reply(200, R"({"ok":true})");
    delay(300);
    ESP.restart();
}

void pictureUpload(){
    auto &up=server.upload();
    if(up.status==UPLOAD_FILE_START){
        pictureStage.reset();pictureComplete=false;pictureReceived=0;
        if(server.header("X-Eink-CSRF")==csrf && authenticated() && up.name=="frame")
            pictureStage=gallery::buffer();
    }else if(up.status==UPLOAD_FILE_WRITE && pictureStage){
        if(up.currentSize>gallery::Bytes-pictureReceived){pictureStage.reset();return;}
        memcpy(pictureStage.get()+pictureReceived,up.buf,up.currentSize);
        pictureReceived+=up.currentSize;
    }else if(up.status==UPLOAD_FILE_END){
        pictureComplete=pictureStage && pictureReceived==gallery::Bytes;
    }else if(up.status==UPLOAD_FILE_ABORTED){
        pictureComplete=false;pictureStage.reset();
    }
}
#include "gallery_http.inc"
void serve(void *) {
    const char *headers[]{"X-Eink-CSRF"};
    server.collectHeaders(headers, 1);
    server.on("/", HTTP_GET, [] {
        if (!authorize()) return;
        server.sendHeader("Cache-Control", "no-store");
        server.sendHeader("X-Frame-Options", "DENY");
        server.send_P(200, "text/html; charset=utf-8", ManagementPage);
    });
    server.on("/api/state", HTTP_GET, status);
    server.on("/api/pictures",HTTP_GET,pictures);

    server.on("/api/pictures/upload",HTTP_POST,[]{
        if(!authorize())return;
        if(server.header("X-Eink-CSRF")!=csrf)return reply(403,R"({"error":"请刷新管理页"})");
        if(!pictureComplete || !pictureStage)return reply(400,R"({"error":"需要 30000 字节双平面点阵"})");
        reply(200,R"({"ok":true})");
    },pictureUpload);
    server.on("/api/layout",HTTP_GET,getClockLines);
    server.on("/api/canvas-draft",HTTP_GET,getCanvasDraft);
    server.on("/api/glyphs",HTTP_POST,getGlyphs);
    server.on("/clock-font-63ba4739.bin",HTTP_GET,[]{
        if (!authorize()) return;
        server.sendHeader("Cache-Control","private, max-age=31536000, immutable");
        server.send_P(200,"application/octet-stream",reinterpret_cast<const char*>(screen::Font12),sizeof screen::Font12);
    });
    server.on("/clock-font-license12",HTTP_GET,[]{
        if (authorize()) server.send_P(200,"text/plain; charset=utf-8",screen::License12);
    });
    server.on("/api/clock/lines",HTTP_GET,getClockLines);
    server.on("/clock-font-cc56bf7f.bin",HTTP_GET,[]{
        if (!authorize()) return;
        server.sendHeader("Cache-Control","private, max-age=31536000, immutable");
        server.send_P(200,"application/octet-stream",reinterpret_cast<const char*>(m3lines::Font),sizeof m3lines::Font);
    });
    server.on("/clock-font-license",HTTP_GET,[]{
        if (authorize()) server.send_P(200,"text/plain; charset=utf-8",m3lines::License);
    });
    server.on("/api/local-fields",HTTP_GET,localFields);
    server.on("/api/local-fields",HTTP_POST,localFields);
    server.on("/api/field-result",HTTP_GET,[]{
        if(!authorize())return;
        xSemaphoreTake(lock,portMAX_DELAY);
        const bool ready=fieldRequest.length() && fieldRequest==server.arg("id");
        const String body=ready?fieldResult:String("{}");
        xSemaphoreGive(lock);
        reply(ready?200:202,body);
    });
    server.on("/api/templates",HTTP_GET,templates);
    server.on("/api/templates",HTTP_POST,templates);
    server.on("/api/action", HTTP_POST, submit);
    server.on("/api/ota", HTTP_POST, otaComplete, otaUpload);
    server.begin();
    for (;;) {
        if (WiFi.status() == WL_CONNECTED) server.handleClient();
        vTaskDelay(pdMS_TO_TICKS(25));
    }
}
}

void startManagement(const String &secret) {
    if (secret.length() < 16) return;
    password = secret;
    char nonce[25];
    snprintf(nonce, sizeof(nonce), "%08lx%08lx%08lx", (unsigned long)esp_random(),
             (unsigned long)esp_random(), (unsigned long)esp_random());
    csrf = nonce;
    lock = xSemaphoreCreateMutex();
    lineViews=static_cast<LineView*>(ps_calloc(LineSlots,sizeof(LineView)));
    if (lock && xTaskCreate(serve, "eink-web", 8192, nullptr, 1, nullptr) != pdPASS) {
        vSemaphoreDelete(lock);
        lock = nullptr;
    }
}

bool managementQueued(){
    if(!lock)return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    const bool waiting=queued;
    xSemaphoreGive(lock);
    return waiting;
}

bool takeManagementCommand(ManagementCommand &out) {
    if (!lock) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool available = queued;
    if (available) {
        out = pending;
        pending.picture.reset();
        pending.clockConfig = "";
        queued = false;
        operation = "正在执行";
    }
    xSemaphoreGive(lock);
    return available;
}

void publishClockLines(size_t slot,const char *id,const String &version,const uint8_t *base,const char *layout,unsigned width,const uint8_t *weather) {
    if (!lock || !lineViews || slot>=LineSlots) return;
    xSemaphoreTake(lock,portMAX_DELAY);
    auto &view=lineViews[slot];
    if (!version.length() || version.length()>=sizeof view.version || strlen(layout)>m3lines::MaxLayout) {
        view.version[0]=0;
    } else {
        strlcpy(view.id,id,sizeof view.id);
        strlcpy(view.version,version.c_str(),sizeof view.version);
        strlcpy(view.layout,layout,sizeof view.layout);
        view.width=width;view.canvas=!base;
        view.live=weather!=nullptr;
        if(base)memcpy(view.base,base,width==212?1264:1728);
        if(weather)memcpy(view.weather,weather,width==212?360:510);
    }
    xSemaphoreGive(lock);
}

void publishManagement(JsonObjectConst state) {
    if (!lock) return;
    String next;
    serializeJson(state, next);
    xSemaphoreTake(lock, portMAX_DELAY);
    snapshot = std::move(next);
    xSemaphoreGive(lock);
}

void publishFieldResult(const String &id,const String &json){
    if(!lock)return;
    xSemaphoreTake(lock,portMAX_DELAY);
    fieldRequest=id;fieldResult=json;
    xSemaphoreGive(lock);
}

void managementProgress(const char *message) {
    if (!lock) return;
    xSemaphoreTake(lock,portMAX_DELAY);
    if(busy && !queued && (!strcmp(pending.action,"canvas") || !strcmp(pending.action,"classic") ||
       !strcmp(pending.action,"layout") || !strcmp(pending.action,"picture") ||
       !strcmp(pending.action,"gallery")))operation=message;
    xSemaphoreGive(lock);
}

void finishManagement(const char *message) {
    if (!lock) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    operation = message;
    busy = false;
    xSemaphoreGive(lock);
}
#endif
