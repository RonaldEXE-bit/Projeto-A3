/* SKY FORCE - Menu / selecao / demonstracao de voo. C11, Win32 + WIC + WinMM.
   Compile: x86_64-w64-mingw32-gcc jogo.c -o jogo.exe -std=c11 -O2 -lwinmm -lgdi32 -luser32 -lmsimg32 -lole32 -lwindowscodecs -luuid -lm -lmfplat -lmfreadwrite -lmfuuid
   Run: wine jogo.exe
   No external SDK or engine. Run from the game directory. */
#define _WIN32_WINNT 0x0601
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <wincodec.h>
#include <mmsystem.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 1280
#define H 720
#define NBUF 4
#define SAMPLES 1024
#define RGBW RGB(244,246,250)
#define DARK RGB(12,19,29)
#define MUTED RGB(169,185,201)

typedef struct { HDC dc; HBITMAP bmp, old; int w,h; } Image;
typedef enum { AIRTON, KEVIN, LUIZ } PilotId;
typedef enum { MENU, SELECT, SETTINGS, HELP, CREDITS, PREVIEW } Screen;
typedef struct { PilotId id; const char *name,*ship,*title,*power,*bannerPath,*shipPath; int stats[4]; COLORREF accent; Image banner, sprite; } Pilot;
static Pilot pilots[3]={
 {AIRTON,"AIRTON RONALDO","XF-09 NEON PHANTOM","FUTURE VANGUARD","SYSTEM OVERLOAD","assets/personagens/airton_banner.png","assets/aeronaves/airton_ship.png",{85,75,85,100},0},
 {KEVIN,"KEVIN CHOQUE","MK-07 IRON THUNDER","IRON SQUADRON","FINAL IMPACT","assets/personagens/kevin_banner.png","assets/aeronaves/kevin_ship.png",{65,100,60,80},0},
 {LUIZ,"LUIZ FELIPE","DS-21 SAND VIPER","DESERT WARRIOR","DEAD SYSTEM","assets/personagens/luiz_banner.png","assets/aeronaves/luiz_ship.png",{95,65,90,70},0}
};
static HWND wnd; static HDC canvas; static HBITMAP back,oldBack; static IWICImagingFactory *wic;
static Image menuBg, cityBg, desertBg, oceanBg, bossBg, tunnelBg;
static int stage=0; /* 0 City, 1 Desert, 2 Ocean, 3 Boss */
static float tunnelTime=0;
static const char *stageNames[]={"CITY / OPERATION LAST HOPE","DESERT / SANDSTORM SQUADRON","OCEAN / RISING TIDE","BOSS / HUMANITY LAST STAND"};
static const char *shortNames[]={"CITY","DESERT","OCEAN","BOSS"};
static const char *stageMusic[]={"assets/sons/City/Music-City.mp3","assets/sons/Desert/Music-Desert.mp3","assets/sons/Ocean/Music-Ocean.mp3","assets/sons/Boss/Music-Boss.mp3"};
static const float stageDuration[4]={75,90,105,0}; static Screen screen=MENU; static PilotId selected=AIRTON;
/* activePilot is assigned only when the player confirms selection. */
static PilotId activePilot=AIRTON; static int focus=0, selectFocus=0, settingFocus=0;
static int mouseX=-1,mouseY=-1,volume=70, musicOn=1,musicOpen=0, missing=0;
static char musicStatus[160]="Audio nao iniciado"; static int micOn=0; static float micLevel=0, threshold=.12f;
static HWAVEIN mic; static WAVEHDR micHeaders[NBUF]; static short micData[NBUF][SAMPLES]; static int micPrepared[NBUF];
static float anim=0, statAnim[4], px=280,py=360, vx=0,vy=0,scroll=0; static ULONGLONG lastTick;
static HFONT fontSmall,fontNormal,fontMedium,fontLarge,fontTitle;
static const char *menuItems[]={"INICIAR JOGO","CONFIGURACOES","COMO JOGAR","CREDITOS","SAIR"};
static int clampi(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static float clampf(float x,float lo,float hi){return x<lo?lo:x>hi?hi:x;}
static void free_image(Image *im){if(im->dc){SelectObject(im->dc,im->old); DeleteDC(im->dc);}if(im->bmp)DeleteObject(im->bmp);memset(im,0,sizeof *im);}
static int load_image(Image *im,const char *path,int sprite){
    IWICBitmapDecoder *dec=NULL; IWICBitmapFrameDecode *frame=NULL; IWICFormatConverter *conv=NULL;
    WCHAR wide[MAX_PATH]; UINT w=0,h=0; BYTE *data=NULL; HRESULT hr=E_FAIL; HDC dc=NULL; HBITMAP bm=NULL; void *pixels=NULL;
    int left=0,top=0,right=0,bottom=0; BITMAPINFO bi; int ok=0;
    if(!wic)goto done;
    if(!MultiByteToWideChar(CP_UTF8,0,path,-1,wide,MAX_PATH))goto done;
    hr=IWICImagingFactory_CreateDecoderFromFilename(wic,wide,NULL,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&dec);if(FAILED(hr))goto done;
    hr=IWICBitmapDecoder_GetFrame(dec,0,&frame);if(FAILED(hr))goto done;
    hr=IWICImagingFactory_CreateFormatConverter(wic,&conv);if(FAILED(hr))goto done;
    hr=IWICFormatConverter_Initialize(conv,(IWICBitmapSource*)frame,&GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom);if(FAILED(hr))goto done;
    hr=IWICFormatConverter_GetSize(conv,&w,&h);if(FAILED(hr)||!w||!h||w>8192||h>8192)goto done;
    data=(BYTE*)malloc((size_t)w*h*4);if(!data)goto done;
    hr=IWICFormatConverter_CopyPixels(conv,NULL,w*4,w*h*4,data);if(FAILED(hr))goto done;
    right=(int)w;bottom=(int)h;
    if(sprite){
        /* Preserve PNG alpha; also remove bright green chroma key if present. */
        left=(int)w;top=(int)h;right=bottom=0;
        for(UINT y=0;y<h;y++)for(UINT x=0;x<w;x++){
            BYTE *p=data+((size_t)y*w+x)*4;
            if(p[3]>240&&p[1]>175&&p[1]>p[0]+85&&p[1]>p[2]+85){p[0]=p[1]=p[2]=p[3]=0;}
            if(p[3]>12){if((int)x<left)left=x;if((int)y<top)top=y;if((int)x+1>right)right=x+1;if((int)y+1>bottom)bottom=y+1;}
        }
        if(right<=left||bottom<=top)goto done;
    }
    memset(&bi,0,sizeof bi);bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=right-left;bi.bmiHeader.biHeight=-(bottom-top);bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    dc=CreateCompatibleDC(NULL);if(!dc)goto done;
    bm=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,NULL,0);if(!bm||!pixels)goto done;
    for(int y=top;y<bottom;y++)memcpy((BYTE*)pixels+(size_t)(y-top)*(right-left)*4,data+((size_t)y*w+left)*4,(size_t)(right-left)*4);
    im->dc=dc;im->bmp=bm;im->old=(HBITMAP)SelectObject(dc,bm);im->w=right-left;im->h=bottom-top;dc=NULL;bm=NULL;ok=1;
done:
    if(bm)DeleteObject(bm);if(dc)DeleteDC(dc);free(data);
    if(conv)IWICFormatConverter_Release(conv);if(frame)IWICBitmapFrameDecode_Release(frame);if(dec)IWICBitmapDecoder_Release(dec);
    if(!ok){missing++;fprintf(stderr,"Imagem indisponivel: %s (0x%08lx)\n",path,(unsigned long)hr);}return ok;
}
/* Animated scenery: decode only the video stream, never its audio. */
#define VIDEO_SPEED 0.45
static IMFSourceReader *videoReader;
static Image videoFrame;
static BYTE *videoPixels;
static int videoId=-1, videoReady, videoFailed[6], mfReady;
static LONG videoStride;
static double videoClock, videoStep=1.0/30.0;
static const char *videoNames[]={"menu_bg.mp4","stage1_city.mp4","stage2_desert.mp4","stage3_ocean.mp4","boss_stage.mp4","tunnel.mp4"};
static void video_close(void){
    if(videoReader) IMFSourceReader_Release(videoReader);
    videoReader=NULL;free_image(&videoFrame);videoPixels=NULL;videoReady=0;videoClock=0;
}
static int video_open(int id){
    WCHAR path[MAX_PATH];char p[MAX_PATH];IMFAttributes *attrs=NULL;IMFMediaType *type=NULL,*actual=NULL;
    HRESULT hr=E_FAIL;UINT64 size=0,rate=0;UINT32 stride=0;BITMAPINFO bi={0};
    const char *dirs[]={"assets/cenarios/Video-Escenes","assets/cenarios/Video-Escenas","assets/cenarios/Video-Scenes","assets/cenarios"};
    if(!mfReady||videoFailed[id])return 0;
    for(int i=0;i<4;i++){snprintf(p,sizeof p,"%s/%s",dirs[i],videoNames[id]);if(GetFileAttributesA(p)!=INVALID_FILE_ATTRIBUTES)break;}
    if(!MultiByteToWideChar(CP_UTF8,0,p,-1,path,MAX_PATH))goto done;
    hr=MFCreateAttributes(&attrs,1);if(FAILED(hr))goto done;
    IMFAttributes_SetUINT32(attrs,&MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE);
    hr=MFCreateSourceReaderFromURL(path,attrs,&videoReader);if(FAILED(hr))goto done;
    hr=IMFSourceReader_SetStreamSelection(videoReader,MF_SOURCE_READER_ALL_STREAMS,FALSE);if(FAILED(hr))goto done;
    hr=IMFSourceReader_SetStreamSelection(videoReader,MF_SOURCE_READER_FIRST_VIDEO_STREAM,TRUE);if(FAILED(hr))goto done;
    hr=MFCreateMediaType(&type);if(FAILED(hr))goto done;
    hr=IMFMediaType_SetGUID(type,&MF_MT_MAJOR_TYPE,&MFMediaType_Video);if(FAILED(hr))goto done;
    hr=IMFMediaType_SetGUID(type,&MF_MT_SUBTYPE,&MFVideoFormat_RGB32);if(FAILED(hr))goto done;
    hr=IMFSourceReader_SetCurrentMediaType(videoReader,MF_SOURCE_READER_FIRST_VIDEO_STREAM,NULL,type);if(FAILED(hr))goto done;
    hr=IMFSourceReader_GetCurrentMediaType(videoReader,MF_SOURCE_READER_FIRST_VIDEO_STREAM,&actual);if(FAILED(hr))goto done;
    hr=IMFMediaType_GetUINT64(actual,&MF_MT_FRAME_SIZE,&size);if(FAILED(hr))goto done;
    videoFrame.w=(int)(size>>32);videoFrame.h=(int)(size&0xffffffffu);
    if(videoFrame.w<=0||videoFrame.h<=0||videoFrame.w>4096||videoFrame.h>4096){hr=E_FAIL;goto done;}
    videoStride=videoFrame.w*4;
    if(SUCCEEDED(IMFMediaType_GetUINT32(actual,&MF_MT_DEFAULT_STRIDE,&stride)))videoStride=(LONG)stride;
    videoStep=1.0/30.0;
    if(SUCCEEDED(IMFMediaType_GetUINT64(actual,&MF_MT_FRAME_RATE,&rate))&&(rate>>32)&&(UINT32)rate)videoStep=(double)(UINT32)rate/(double)(rate>>32);
    if(videoStep<1.0/120||videoStep>1)videoStep=1.0/30;
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=videoFrame.w;bi.bmiHeader.biHeight=-videoFrame.h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    videoFrame.dc=CreateCompatibleDC(NULL);if(!videoFrame.dc){hr=E_FAIL;goto done;}
    videoFrame.bmp=CreateDIBSection(videoFrame.dc,&bi,DIB_RGB_COLORS,(void**)&videoPixels,NULL,0);if(!videoFrame.bmp||!videoPixels){hr=E_FAIL;goto done;}
    videoFrame.old=(HBITMAP)SelectObject(videoFrame.dc,videoFrame.bmp);hr=S_OK;
done:
    if(actual)IMFMediaType_Release(actual);if(type)IMFMediaType_Release(type);if(attrs)IMFAttributes_Release(attrs);
    if(FAILED(hr)){fprintf(stderr,"Video indisponivel: %s (0x%08lx). Usando PNG.\n",p,(unsigned long)hr);video_close();videoFailed[id]=1;return 0;}
    return 1;
}
static int video_next(void){
    for(int tries=0;tries<8;tries++){
        DWORD flags=0;IMFSample *sample=NULL;IMFMediaBuffer *buf=NULL;BYTE *src=NULL;DWORD length=0;LONGLONG stamp=0;
        HRESULT hr=IMFSourceReader_ReadSample(videoReader,MF_SOURCE_READER_FIRST_VIDEO_STREAM,0,NULL,&flags,&stamp,&sample);
        if(FAILED(hr)||(flags&MF_SOURCE_READERF_ERROR)){if(sample)IMFSample_Release(sample);return 0;}
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM){PROPVARIANT pos={0};pos.vt=VT_I8;pos.hVal.QuadPart=0;if(sample)IMFSample_Release(sample);if(FAILED(IMFSourceReader_SetCurrentPosition(videoReader,&GUID_NULL,&pos)))return 0;continue;}
        if(!sample)continue;
        hr=IMFSample_ConvertToContiguousBuffer(sample,&buf);
        if(SUCCEEDED(hr)){
            hr=IMFMediaBuffer_Lock(buf,&src,NULL,&length);
            if(SUCCEEDED(hr)){
                size_t pitch=(size_t)(videoStride<0?-(long long)videoStride:videoStride),row=(size_t)videoFrame.w*4;
                if(pitch>=row&&pitch*(videoFrame.h-1)+row<=length){
                    for(int y=0;y<videoFrame.h;y++){size_t sy=videoStride<0?(size_t)(videoFrame.h-1-y):(size_t)y;memcpy(videoPixels+(size_t)y*row,src+sy*pitch,row);}videoReady=1;
                }else hr=E_FAIL;
                IMFMediaBuffer_Unlock(buf);
            }IMFMediaBuffer_Release(buf);
        }IMFSample_Release(sample);return SUCCEEDED(hr);
    }return 0;
}
static void video_tick(float dt){
    int id=screen==SELECT?-1:screen==PREVIEW?(tunnelTime>0?5:stage+1):0;
    if(id!=videoId){video_close();videoId=id;if(id>=0&&video_open(id)){if(!video_next()){video_close();videoFailed[id]=1;}}}
    if(!videoReader)return;
    videoClock+=dt*VIDEO_SPEED;
    if(videoClock>=videoStep){videoClock=fmod(videoClock,videoStep);if(!video_next()){fprintf(stderr,"Falha ao decodificar %s; usando PNG.\n",videoNames[id]);video_close();videoFailed[id]=1;}}
}

static void rect(int x,int y,int w,int h,COLORREF c){RECT r={x,y,x+w,y+h};HBRUSH b=CreateSolidBrush(c);FillRect(canvas,&r,b);DeleteObject(b);}
static void outline(int x,int y,int w,int h,COLORREF c){RECT r={x,y,x+w,y+h};HBRUSH b=CreateSolidBrush(c);FrameRect(canvas,&r,b);DeleteObject(b);}
static void txt(int x,int y,const char *s,HFONT f,COLORREF c){HFONT old=(HFONT)SelectObject(canvas,f);SetBkMode(canvas,TRANSPARENT);SetTextColor(canvas,c);TextOutA(canvas,x,y,s,(int)strlen(s));SelectObject(canvas,old);}
static void center(int x,int y,int w,int h,const char *s,HFONT f,COLORREF c){RECT r={x,y,x+w,y+h};HFONT old=(HFONT)SelectObject(canvas,f);SetBkMode(canvas,TRANSPARENT);SetTextColor(canvas,c);DrawTextA(canvas,s,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);SelectObject(canvas,old);}
static void shade(int x,int y,int w,int h,COLORREF color,BYTE opacity){
    HDC d=CreateCompatibleDC(canvas);HBITMAP b=CreateCompatibleBitmap(canvas,1,1);if(!d||!b){if(b)DeleteObject(b);if(d)DeleteDC(d);return;}HGDIOBJ old=SelectObject(d,b);SetPixel(d,0,0,color);BLENDFUNCTION blend={AC_SRC_OVER,0,opacity,0};AlphaBlend(canvas,x,y,w,h,d,0,0,1,1,blend);SelectObject(d,old);DeleteObject(b);DeleteDC(d);
}
static void image_bg(Image *im){
    if(im==&menuBg && videoId==0 && videoReady)im=&videoFrame;
    rect(0,0,W,H,RGB(20,30,48));if(!im->dc)return;
    /* cover without distortion, center crop */
    int sw=im->w,sh=im->h;if((double)sw/sh>(double)W/H)sw=sh*W/H;else sh=sw*H/W;
    SetStretchBltMode(canvas,COLORONCOLOR);StretchBlt(canvas,0,0,W,H,im->dc,(im->w-sw)/2,(im->h-sh)/2,sw,sh,SRCCOPY);
}
static void ship_draw(Pilot *p,int cx,int cy,int maxW,int maxH){
    Image *im=&p->sprite;if(im->dc){double s=fmin((double)maxW/im->w,(double)maxH/im->h);int w=(int)(im->w*s),h=(int)(im->h*s);BLENDFUNCTION b={AC_SRC_OVER,0,255,AC_SRC_ALPHA};AlphaBlend(canvas,cx-w/2,cy-h/2,w,h,im->dc,0,0,im->w,im->h,b);}
    else{POINT pts[]={{cx-65,cy-16},{cx-45,cy-32},{cx-18,cy-10},{cx+75,cy},{cx-18,cy+18},{cx-65,cy+13}};HBRUSH b=CreateSolidBrush(p->accent);HGDIOBJ old=SelectObject(canvas,b);Polygon(canvas,pts,6);SelectObject(canvas,old);DeleteObject(b);}
}
static int inside(int x,int y,int w,int h){return mouseX>=x&&mouseX<x+w&&mouseY>=y&&mouseY<y+h;}
static void button(int x,int y,int w,int h,const char *label,int chosen,COLORREF accent){int hot=inside(x,y,w,h)||chosen;rect(x,y,w,h,hot?accent:RGB(18,28,40));outline(x,y,w,h,hot?RGBW:RGB(81,99,120));center(x,y,w,h,label,fontMedium,hot?DARK:RGBW);}
static void header(const char *label){shade(0,0,W,76,DARK,235);rect(0,74,W,2,RGB(194,155,86));txt(32,20,label,fontLarge,RGBW);}
static void footer(const char *label){shade(0,660,W,60,DARK,240);txt(32,678,label,fontSmall,MUTED);}
static void bar(int x,int y,int w,int h,float value,COLORREF accent){rect(x,y,w,h,RGB(51,63,78));rect(x,y,(int)(w*clampf(value,0,1)),h,accent);outline(x,y,w,h,RGB(103,119,136));}
static void audio_error(MCIERROR e){char msg[130];if(!mciGetErrorStringA(e,msg,sizeof msg))snprintf(msg,sizeof msg,"MCI erro %lu",(unsigned long)e);snprintf(musicStatus,sizeof musicStatus,"MP3: %s",msg);fprintf(stderr,"%s\n",musicStatus);}
static void audio_volume(void){if(musicOpen){char cmd[80];snprintf(cmd,sizeof cmd,"setaudio sky_menu volume to %d",musicOn?volume*10:0);mciSendStringA(cmd,NULL,0,NULL);}}
static void audio_start(void){char cmd[256]; const char *path=screen==PREVIEW?stageMusic[stage]:"assets/sons/Menu/Music-Menu.mp3"; MCIERROR e;if(!musicOn)return;if(musicOpen){mciSendStringA("play sky_menu repeat",NULL,0,NULL);audio_volume();return;}
    snprintf(cmd,sizeof cmd,"open \"%s\" type mpegvideo alias sky_menu",path);e=mciSendStringA(cmd,NULL,0,NULL);
    if(e){snprintf(cmd,sizeof cmd,"open \"%s\" alias sky_menu",path);e=mciSendStringA(cmd,NULL,0,NULL);}
    if(e){audio_error(e);return;}musicOpen=1;audio_volume();e=mciSendStringA("play sky_menu repeat",NULL,0,NULL);if(e)e=mciSendStringA("play sky_menu",NULL,0,NULL);if(e){audio_error(e);mciSendStringA("close sky_menu",NULL,0,NULL);musicOpen=0;return;}snprintf(musicStatus,sizeof musicStatus,"MP3: %s",path);
}
static void audio_stop(void){if(musicOpen){mciSendStringA("stop sky_menu",NULL,0,NULL);mciSendStringA("close sky_menu",NULL,0,NULL);musicOpen=0;}}
static void audio_tick(void){static float next=0;if(anim<next)return;next=anim+1;if(musicOpen&&musicOn&&tunnelTime<=0){char mode[32]={0};if(!mciSendStringA("status sky_menu mode",mode,sizeof mode,NULL)&&!strcmp(mode,"stopped")){mciSendStringA("seek sky_menu to start",NULL,0,NULL);mciSendStringA("play sky_menu",NULL,0,NULL);}}}
static void toggle_music(void){musicOn=!musicOn;if(musicOn)audio_start();else{audio_stop();strcpy(musicStatus,"Musica desativada");}}

/* Independent MCI voices: music is never stopped by a short effect. */
enum { FX_AIRTON, FX_KEVIN, FX_LUIZ, FX_ENEMY, FX_HIT, FX_EXPLOSION, FX_PLAYER, FX_FALL, FX_SUPER, FX_COUNT };
#define FX_VOICES 4
static const char *fxPaths[FX_COUNT]={
 "assets/sons/Tiros/Airton/Tiro-Airton.mp3",
 "assets/sons/Tiros/Kevin/Tiro-Kevin.mp3",
 "assets/sons/Tiros/Luiz/Tiro-Luiz.mp3",
 "assets/sons/Tiros/Enemy/Tiro-Enemy.mp3",
 "assets/sons/Tiros/Enemy/Hit-Enemy.mp3",
 "assets/sons/Tiros/Enemy/Explosion-Enemy.mp3",
 "assets/sons/Tiros/Hit/Hit-Player.mp3",
 "assets/sons/Tiros/Kevin/Nuke/kevin_super_fall.wav",
 "assets/sons/Tiros/Kevin/Nuke/kevin_super_explosion.wav"
};
static int fxOpen[FX_COUNT][FX_VOICES],fxNext[FX_COUNT];
static void fx_init(void){
 for(int i=0;i<FX_COUNT;i++){
  if(GetFileAttributesA(fxPaths[i])==INVALID_FILE_ATTRIBUTES){fprintf(stderr,"Efeito opcional ausente: %s\n",fxPaths[i]);continue;}
  for(int j=0;j<FX_VOICES;j++){char cmd[512];snprintf(cmd,sizeof cmd,"open \"%s\" alias fx%d_%d",fxPaths[i],i,j);MCIERROR e=mciSendStringA(cmd,NULL,0,NULL);if(e){fprintf(stderr,"Efeito indisponivel: %s (%lu)\n",fxPaths[i],(unsigned long)e);break;}fxOpen[i][j]=1;}
 }
}
static void fx_play(int id){
 if(id<0||id>=FX_COUNT||volume<=0)return;
 int slot=-1; char cmd[100],mode[32];
 for(int k=0;k<FX_VOICES;k++){int j=(fxNext[id]+k)%FX_VOICES;if(!fxOpen[id][j])continue;if(slot<0)slot=j;snprintf(cmd,sizeof cmd,"status fx%d_%d mode",id,j);if(!mciSendStringA(cmd,mode,sizeof mode,NULL)&&strcmp(mode,"playing")){slot=j;break;}}
 if(slot<0)return;fxNext[id]=(slot+1)%FX_VOICES;
 snprintf(cmd,sizeof cmd,"stop fx%d_%d",id,slot);mciSendStringA(cmd,NULL,0,NULL);
 snprintf(cmd,sizeof cmd,"seek fx%d_%d to start",id,slot);mciSendStringA(cmd,NULL,0,NULL);
 snprintf(cmd,sizeof cmd,"setaudio fx%d_%d volume to %d",id,slot,volume*(id==FX_ENEMY||id==FX_HIT?5:8));mciSendStringA(cmd,NULL,0,NULL);
 snprintf(cmd,sizeof cmd,"play fx%d_%d",id,slot);mciSendStringA(cmd,NULL,0,NULL);
}
static void fx_stop_all(void){for(int i=0;i<FX_COUNT;i++)for(int j=0;j<FX_VOICES;j++)if(fxOpen[i][j]){char cmd[80];snprintf(cmd,sizeof cmd,"stop fx%d_%d",i,j);mciSendStringA(cmd,NULL,0,NULL);}}
static void fx_close(void){for(int i=0;i<FX_COUNT;i++)for(int j=0;j<FX_VOICES;j++)if(fxOpen[i][j]){char cmd[80];snprintf(cmd,sizeof cmd,"close fx%d_%d",i,j);mciSendStringA(cmd,NULL,0,NULL);}}
static void mic_stop(void){if(mic){waveInStop(mic);waveInReset(mic);for(int i=0;i<NBUF;i++)if(micPrepared[i])waveInUnprepareHeader(mic,&micHeaders[i],sizeof(WAVEHDR));waveInClose(mic);}mic=NULL;micOn=0;micLevel=0;memset(micPrepared,0,sizeof micPrepared);}
static int mic_start(void){WAVEFORMATEX f={WAVE_FORMAT_PCM,1,16000,32000,2,16,0};if(waveInOpen(&mic,WAVE_MAPPER,&f,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){mic=NULL;return 0;}
    for(int i=0;i<NBUF;i++){memset(&micHeaders[i],0,sizeof(WAVEHDR));micHeaders[i].lpData=(LPSTR)micData[i];micHeaders[i].dwBufferLength=sizeof micData[i];if(waveInPrepareHeader(mic,&micHeaders[i],sizeof(WAVEHDR))!=MMSYSERR_NOERROR){mic_stop();return 0;}micPrepared[i]=1;if(waveInAddBuffer(mic,&micHeaders[i],sizeof(WAVEHDR))!=MMSYSERR_NOERROR){mic_stop();return 0;}}
    if(waveInStart(mic)!=MMSYSERR_NOERROR){mic_stop();return 0;}micOn=1;return 1;
}
static void mic_tick(void){if(!micOn)return;float max=0;int got=0;for(int i=0;i<NBUF;i++)if(micHeaders[i].dwFlags&WHDR_DONE){unsigned n=micHeaders[i].dwBytesRecorded/2;if(n>SAMPLES)n=SAMPLES;double sum=0;for(unsigned j=0;j<n;j++){double s=micData[i][j]/32768.0;sum+=s*s;}float rms=n?(float)sqrt(sum/n):0;if(rms>max)max=rms;got=1;micHeaders[i].dwBytesRecorded=0;if(waveInAddBuffer(mic,&micHeaders[i],sizeof(WAVEHDR))!=MMSYSERR_NOERROR){mic_stop();return;}}if(got)micLevel=micLevel*.45f+max*.55f;else micLevel*=.985f;}
/* City arcade: abstract energy orbs, alien sprites and visual feedback. */
#define MAX_ORBS 120
#define MAX_ALIENS 24
typedef struct {float x,y,vx,vy,life;} Orb;
typedef struct {float x,y,age,base; int type,hp,group;} Alien;
typedef struct {float x,y,vx,vy,life;} Spark;
static Orb orbs[MAX_ORBS]; static Alien aliens[MAX_ALIENS]; static Spark sparks[180];
static Image kevinBonus;
static Image cityEnemy[3], desertEnemy[3], oceanEnemy[3], bossEnemy[3];
static int bossWave;
static float stageTime,spawnTime,cooldown,shake,shakePower,health,invuln;
static int held,score,defeated,ended;
static Orb hostile[80]; static float hostileTimer, bonusTime, bonusCooldown;
static void reset_city(void){memset(hostile,0,sizeof hostile);hostileTimer=1;bonusTime=bonusCooldown=0;fx_stop_all();memset(orbs,0,sizeof orbs);memset(aliens,0,sizeof aliens);memset(sparks,0,sizeof sparks);stageTime=0;spawnTime=1;cooldown=shake=shakePower=invuln=0;health=100;held=score=defeated=ended=bossWave=0;}
static void camera_bump(float power,float time){if(power>=shakePower||shake<=0){shakePower=power;shake=time;}}
static void emit_orb(void){if(ended||tunnelTime>0||mouseX<0||mouseY<96||mouseY>660)return;float x=px+65,y=py,dx=mouseX-x,dy=mouseY-y,l=sqrtf(dx*dx+dy*dy);if(l<1){dx=1;dy=0;l=1;}for(int i=0;i<MAX_ORBS;i++)if(orbs[i].life<=0){orbs[i]=(Orb){x,y,dx/l*650,dy/l*650,1.9f};camera_bump(2,.065f);fx_play(activePilot);break;}}
static void burst(float x,float y){for(int j=0;j<16;j++)for(int i=0;i<180;i++)if(sparks[i].life<=0){float a=(float)j*6.283185f/16;float v=45+rand()%130;sparks[i]=(Spark){x,y,cosf(a)*v,sinf(a)*v,.35f+(rand()%25)/100.f};break;}}
static void city_tick(float dt){shake=fmaxf(0,shake-dt);if(shake==0)shakePower=0;if(ended)return;
 if(tunnelTime>0){tunnelTime-=dt;held=0;px+=(280-px)*fminf(dt*2,1);py+=(360-py)*fminf(dt*2,1);if(tunnelTime<=0){tunnelTime=0;stage++;stageTime=0;bossWave=0;spawnTime=1;scroll=0;audio_start();}return;}
 stageTime+=dt;cooldown-=dt;invuln=fmaxf(0,invuln-dt);if(held&&GetForegroundWindow()==wnd&&cooldown<=0){emit_orb();cooldown=.15f;}spawnTime-=dt;if(spawnTime<=0&&(stage<3?stageTime<stageDuration[stage]:!ended)){for(int i=0;i<MAX_ALIENS-1;i++)if(aliens[i].hp<=0){int t=(int)(stageTime/15+rand()%2)%3;float y=145+rand()%430;aliens[i]=(Alien){W+100,y,0,y,t,1+t+stage,stage==3?rand()%3:stage};break;}spawnTime=fmaxf(.85f,2.1f-stage*.25f-stageTime*.012f);}
 for(int i=0;i<MAX_ORBS;i++)if(orbs[i].life>0){Orb *b=&orbs[i];b->life-=dt;b->x+=b->vx*dt;b->y+=b->vy*dt;if(b->x<0||b->x>W||b->y<96||b->y>660){b->life=0;continue;}for(int j=0;j<MAX_ALIENS;j++){Alien *a=&aliens[j];if(a->hp>0&&fabsf(b->x-a->x)<(a->group==3?(a->type==2?155:105):42+a->type*8)&&fabsf(b->y-a->y)<(a->group==3?(a->type==2?100:65):25+a->type*5)){b->life=0;if(--a->hp==0){score+=100*(a->type+1);defeated++;burst(a->x,a->y);camera_bump(5,.15f);fx_play(FX_EXPLOSION);}else fx_play(FX_HIT);break;}}}
 int alive=0;for(int i=0;i<MAX_ALIENS;i++)if(aliens[i].hp>0){Alien *a=&aliens[i];a->age+=dt;if(a->group==3){a->x=fmaxf(a->type==2?970:1040,a->x-95*dt);a->y=a->base+sinf(a->age*.8f)*35;alive++;continue;}a->x-=(115+stage*12-a->type*22)*dt;a->y=clampf(a->base+sinf(a->age*(1.5f+a->type*.6f+stage*.7f))*(20+a->type*13+stage*24),125,620);if(a->x<-100){a->hp=0;continue;}if(invuln<=0&&fabsf(a->x-px)<65&&fabsf(a->y-py)<38){health-=18;invuln=1;fx_play(FX_PLAYER);burst(px,py);camera_bump(5,.15f);a->hp=0;}else alive++;}

 hostileTimer-=dt;
 if(hostileTimer<=0){hostileTimer=1.1f;for(int j=0;j<MAX_ALIENS;j++)if(aliens[j].hp>0&&aliens[j].x<W-30){for(int k=0;k<80;k++)if(hostile[k].life<=0){hostile[k]=(Orb){aliens[j].x-25,aliens[j].y,-205,0,6};fx_play(FX_ENEMY);break;}break;}}
 for(int k=0;k<80;k++)if(hostile[k].life>0){Orb *b=&hostile[k];b->life-=dt;b->x+=b->vx*dt;if(b->x<0){b->life=0;continue;}if(invuln<=0&&fabsf(b->x-px)<48&&fabsf(b->y-py)<24){b->life=0;health-=10;invuln=1;fx_play(FX_PLAYER);camera_bump(5,.14f);}}
 bonusCooldown=fmaxf(0,bonusCooldown-dt);
 if(bonusTime>0){bonusTime-=dt;if(bonusTime<=0){bonusTime=0;fx_play(FX_SUPER);for(int j=0;j<MAX_ALIENS;j++)if(aliens[j].hp>0&&aliens[j].group!=3){burst(aliens[j].x,aliens[j].y);aliens[j].hp=0;score+=100;defeated++;}memset(hostile,0,sizeof hostile);camera_bump(5,.18f);}}
 for(int i=0;i<180;i++)if(sparks[i].life>0){sparks[i].life-=dt;sparks[i].x+=sparks[i].vx*dt;sparks[i].y+=sparks[i].vy*dt;}
 if(health<=0){health=0;ended=1;held=0;}else if(stage<3&&stageTime>=stageDuration[stage]&&!alive){held=0;if(stage<3){tunnelTime=5;scroll=0;memset(hostile,0,sizeof hostile);bonusTime=0;fx_stop_all();memset(orbs,0,sizeof orbs);memset(sparks,0,sizeof sparks);audio_stop();}else{ended=2;}}
 if(stage==3&&!ended){int carriers=0;for(int i=0;i<MAX_ALIENS;i++)if(aliens[i].hp>0&&aliens[i].group==3)carriers++;if(!carriers&&bossWave<3&&stageTime>6){for(int i=0;i<MAX_ALIENS;i++)if(aliens[i].hp<=0){int t=bossWave++;aliens[i]=(Alien){W+180,360,0,360,t,t==2?150:45,3};break;}}else if(!carriers&&bossWave==3){ended=2;held=0;audio_stop();}}}
static void city_objects(void){for(int i=0;i<MAX_ALIENS;i++)if(aliens[i].hp>0){Alien *a=&aliens[i];Image *im=a->group==3?&bossEnemy[a->type]:a->group==2?&oceanEnemy[a->type]:a->group==1?&desertEnemy[a->type]:&cityEnemy[a->type];int w=a->group==3?(a->type==2?360:240):100+a->type*30,h=a->group==3?(a->type==2?240:150):55+a->type*12;int x=(int)a->x,y=(int)a->y;if(im->dc){float scale=fminf((float)w/im->w,(float)h/im->h);w=(int)(im->w*scale);h=(int)(im->h*scale);BLENDFUNCTION b={AC_SRC_OVER,0,255,AC_SRC_ALPHA};AlphaBlend(canvas,x-w/2,y-h/2,w,h,im->dc,0,0,im->w,im->h,b);}else{rect(x-w/2,y-h/2,w,h,RGB(145,55,195));rect(x-15,y-8,30,16,RGB(245,125,255));}if(a->group==3){bar(x-w/2,y-h/2-18,w,9,a->hp/(a->type==2?150.f:45.f),RGB(220,70,160));}}
 for(int i=0;i<MAX_ORBS;i++)if(orbs[i].life>0){Orb *b=&orbs[i];int x=(int)b->x,y=(int)b->y;rect(x-7,y-4,14,8,RGB(65,210,255));rect(x-4,y-2,8,4,RGBW);}
 for(int k=0;k<80;k++)if(hostile[k].life>0){int x=(int)hostile[k].x,y=(int)hostile[k].y;rect(x-8,y-5,16,10,RGB(231,67,171));rect(x-4,y-2,8,4,RGBW);}
 if(bonusTime>0){int y=(int)(110+(3-bonusTime)*160);if(kevinBonus.dc){int h=100,w=(int)(100.f*kevinBonus.w/kevinBonus.h);if(w<1)w=1;BLENDFUNCTION b={AC_SRC_OVER,0,255,AC_SRC_ALPHA};AlphaBlend(canvas,640-w/2,y-h/2,w,h,kevinBonus.dc,0,0,kevinBonus.w,kevinBonus.h,b);}else{rect(625,y,30,50,RGB(235,190,90));}}
 for(int i=0;i<180;i++)if(sparks[i].life>0){Spark *p=&sparks[i];rect((int)p->x,(int)p->y,4,4,RGB(255,190,65));}}
static void change_screen(Screen s){Screen old=screen;if(old==SETTINGS&&s!=SETTINGS)mic_stop();if(s==PREVIEW){activePilot=selected;px=280;py=360;vx=vy=scroll=0;stage=0;tunnelTime=0;reset_city();audio_stop();}else if(old==PREVIEW){fx_stop_all();held=0;ReleaseCapture();audio_stop();tunnelTime=0;}screen=s;if(s==PREVIEW||old==PREVIEW)audio_start();if(s==SELECT)selectFocus=selected;}
static void choose(int i){selected=(PilotId)((i+3)%3);selectFocus=selected;}
static void draw_menu(void){image_bg(&menuBg);shade(0,0,W,H,DARK,103);shade(0,0,535,H,DARK,170);txt(48,52,"SKY FORCE",fontTitle,RGB(255,223,154));txt(53,143,"A L I E N   I N V A S I O N",fontMedium,RGBW);rect(53,187,450,3,RGB(225,170,82));txt(53,205,"ARCADE  /  CAMPANHA AEREA",fontSmall,MUTED);
    for(int i=0;i<5;i++)button(53,264+i*65,440,53,menuItems[i],focus==i,RGB(227,177,87));
    txt(53,610,"3 PILOTOS  |  4 FASES  |  SUPER POR VOZ",fontSmall,RGBW);footer("SKY FORCE   /   BUILD 0.5   /   C + WIN32    |    SETAS + ENTER OU MOUSE");
}
static void draw_select(void){Pilot *p=&pilots[selected];image_bg(&p->banner);shade(0,0,435,H,DARK,185);header("SELECIONE SEU PILOTO");txt(34,104,p->title,fontSmall,p->accent);txt(32,130,p->name,fontLarge,RGBW);txt(34,180,p->ship,fontNormal,RGBW);
    const char *labels[]={"VELOCIDADE","RESISTENCIA","AGILIDADE","ENERGIA"};for(int i=0;i<4;i++){char val[16];snprintf(val,sizeof val,"%d",p->stats[i]);txt(35,232+i*65,labels[i],fontSmall,MUTED);txt(365,232+i*65,val,fontSmall,RGBW);bar(35,258+i*65,365,13,statAnim[i]/100,p->accent);}
    txt(35,507,"SUPER ESPECIAL",fontSmall,MUTED);txt(35,531,p->power,fontMedium,p->accent);txt(35,569,"Comando planejado: FIRE",fontSmall,RGBW);
    ship_draw(p,650,360+(int)(sin(anim*2.3)*13),405,205);center(446,480,410,32,p->ship,fontNormal,RGBW);
    shade(0,620,W,100,DARK,240);for(int i=0;i<3;i++){const char *n[]={"AIRTON","KEVIN","LUIZ"};button(25+i*185,637,170,55,n[i],selected==i,pilots[i].accent);}button(600,637,170,55,"VOLTAR",selectFocus==3,RGB(180,194,208));button(795,637,455,55,"INICIAR MISSAO",selectFocus==4,p->accent);
}
static int micTried=0;
static void draw_settings(void){image_bg(&menuBg);shade(0,0,W,H,DARK,210);header("CONFIGURACOES");txt(100,112,"AUDIO E MICROFONE",fontLarge,RGBW);char s[80];snprintf(s,sizeof s,"MUSICA: %s",musicOn?"LIGADA":"DESLIGADA");button(100,187,470,52,s,settingFocus==0,RGB(227,177,87));txt(100,251,musicStatus,fontSmall,MUTED);snprintf(s,sizeof s,"VOLUME: %d%%",volume);txt(100,295,s,fontMedium,RGBW);button(100,340,72,46,"-",settingFocus==1,RGB(227,177,87));bar(191,352,290,20,volume/100.f,RGB(227,177,87));button(498,340,72,46,"+",settingFocus==2,RGB(227,177,87));
    button(665,187,505,52,micOn?"PARAR TESTE DO MICROFONE":"TESTAR MICROFONE",settingFocus==3,RGB(80,209,235));txt(665,256,micOn?"Microfone ativo - fale normalmente":micTried?"Teste encerrado ou dispositivo indisponivel":"Microfone desligado",fontSmall,MUTED);bar(665,292,505,26,micLevel*4,RGB(80,209,235));txt(665,338,"Medidor de intensidade (nao reconhece palavras)",fontSmall,RGBW);snprintf(s,sizeof s,"Sensibilidade de teste: %.0f%%",threshold*100);txt(665,389,s,fontNormal,RGBW);button(665,431,72,46,"-",settingFocus==4,RGB(80,209,235));button(1098,431,72,46,"+",settingFocus==5,RGB(80,209,235));bar(755,443,325,20,threshold/.35f,RGB(80,209,235));txt(665,495,micOn&&micLevel>=threshold?"VOZ DETECTADA (intensidade)":"Aguardando sinal acima do limite",fontSmall,RGBW);button(100,563,240,55,"VOLTAR",settingFocus==6,RGB(227,177,87));footer("ESC: VOLTAR   |   TAB / SETAS: NAVEGAR   |   ENTER: CONFIRMAR");}
static void draw_info(int credits){image_bg(&menuBg);shade(0,0,W,H,DARK,222);header(credits?"CREDITOS":"COMO JOGAR");if(credits){txt(90,140,"SKY FORCE / ALIEN INVASION",fontLarge,RGB(227,177,87));txt(90,220,"Projeto academico - desenvolvimento em linguagem C",fontMedium,RGBW);txt(90,280,"Pilotos: Airton Ronaldo, Kevin Choque e Luiz Felipe",fontNormal,RGBW);txt(90,340,"Tecnologia: Win32, WIC, GDI e WinMM",fontNormal,MUTED);txt(90,395,"Versao 0.4 - Campanha completa",fontNormal,MUTED);}else{const char *lines[]={"TECLADO / WASD ou setas: movimentar a aeronave","MOUSE / clique para energia; segure para repetir","MICROFONE / teste de intensidade nas configuracoes","FIRE / comando de voz reservado para a integracao futura","MONITOR / graficos, interface e animacoes","ALTO-FALANTES / trilha sonora do menu","City > Desert > Ocean > Boss."};for(int i=0;i<7;i++)txt(90,128+i*58,lines[i],fontNormal,i==3?RGB(227,177,87):RGBW);}button(90,568,240,55,"VOLTAR",1,RGB(227,177,87));footer("ESC OU ENTER PARA VOLTAR");}
static void draw_preview(void){Pilot *p=&pilots[activePilot];rect(0,0,W,H,RGB(25,38,55));Image *bg=tunnelTime>0?&tunnelBg:stage==3?&bossBg:stage==2?&oceanBg:stage==1?&desertBg:&cityBg;if(videoReady && videoId==(tunnelTime>0?5:stage+1)){image_bg(&videoFrame);}else if(bg->dc){int span=(int)((double)bg->w*H/bg->h);if(span<W)span=W;int off=(int)scroll%span;for(int x=-off;x<W;x+=span)StretchBlt(canvas,x,0,span,H,bg->dc,0,0,bg->w,bg->h,SRCCOPY);}city_objects();if(invuln<=0||((int)(anim*12)%2)==0)ship_draw(p,(int)px,(int)py,150,75);shade(0,0,W,96,DARK,220);txt(26,16,tunnelTime>0?"TUNEL / PROXIMA AREA":stageNames[stage],fontMedium,p->accent);txt(26,51,p->name,fontNormal,RGBW);char status[100];if(stage==3)snprintf(status,sizeof status,"PONTOS %06d | NODRIZA %d/3",score,bossWave);else snprintf(status,sizeof status,"PONTOS %06d   |   TEMPO %02d s",score,(int)fmaxf(0,stageDuration[stage]-stageTime));txt(620,20,status,fontNormal,RGBW);bar(620,80,300,10,health/100,RGB(85,220,140));txt(620,52,"ESC: voltar para a selecao",fontSmall,MUTED);if(mouseX>=0&&mouseY>=96&&mouseY<660){HPEN pen=CreatePen(PS_SOLID,2,p->accent);HGDIOBJ op=SelectObject(canvas,pen),ob=SelectObject(canvas,GetStockObject(NULL_BRUSH));Ellipse(canvas,mouseX-13,mouseY-13,mouseX+13,mouseY+13);MoveToEx(canvas,mouseX-20,mouseY,NULL);LineTo(canvas,mouseX+20,mouseY);MoveToEx(canvas,mouseX,mouseY-20,NULL);LineTo(canvas,mouseX,mouseY+20);SelectObject(canvas,ob);SelectObject(canvas,op);DeleteObject(pen);}footer("WASD / SETAS: VOAR   |   CLIQUE: ENERGIA   |   SEGURE: REPETIR   |   F: TESTE KEVIN   |   ESC: VOLTAR");if(tunnelTime>0){shade(0,285,W,115,DARK,160);center(0,290,W,45,shortNames[stage],fontLarge,RGBW);center(0,340,W,40,stageNames[stage+1],fontNormal,RGBW);}if(ended){shade(0,0,W,H,DARK,185);center(0,265,W,70,ended==2?"CAMPANHA CONCLUIDA":"FIM DA MISSAO",fontLarge,RGBW);center(0,350,W,45,"R: repetir   |   ESC: selecao de pilotos",fontNormal,RGBW);}}
static void render(void){switch(screen){case MENU:draw_menu();break;case SELECT:draw_select();break;case SETTINGS:draw_settings();break;case HELP:draw_info(0);break;case CREDITS:draw_info(1);break;case PREVIEW:draw_preview();break;}if(missing&&screen==MENU){char s[80];snprintf(s,sizeof s,"%d PNG(s) nao carregados - veja o terminal",missing);txt(640,620,s,fontSmall,RGB(255,200,100));}}
static void menu_action(int i){switch(i){case 0:change_screen(SELECT);break;case 1:settingFocus=0;change_screen(SETTINGS);break;case 2:change_screen(HELP);break;case 3:change_screen(CREDITS);break;case 4:DestroyWindow(wnd);break;}}
static void settings_action(int i){switch(i){case 0:toggle_music();break;case 1:volume=clampi(volume-10,0,100);audio_volume();break;case 2:volume=clampi(volume+10,0,100);audio_volume();break;case 3:micTried=1;if(micOn)mic_stop();else mic_start();break;case 4:threshold=clampf(threshold-.02f,.02f,.35f);break;case 5:threshold=clampf(threshold+.02f,.02f,.35f);break;case 6:change_screen(MENU);break;}}
static void click(void){switch(screen){case MENU:for(int i=0;i<5;i++)if(inside(53,264+i*65,440,53)){focus=i;menu_action(i);return;}break;case SELECT:for(int i=0;i<3;i++)if(inside(25+i*185,637,170,55)){choose(i);return;}if(inside(600,637,170,55))change_screen(MENU);else if(inside(795,637,455,55))change_screen(PREVIEW);break;case SETTINGS:{int r[7][4]={{100,187,470,52},{100,340,72,46},{498,340,72,46},{665,187,505,52},{665,431,72,46},{1098,431,72,46},{100,563,240,55}};for(int i=0;i<7;i++)if(inside(r[i][0],r[i][1],r[i][2],r[i][3])){settingFocus=i;settings_action(i);return;}break;}case HELP:case CREDITS:if(inside(90,568,240,55))change_screen(MENU);break;default:break;}}
static void key(WPARAM k){if(screen==PREVIEW&&k=='F'&&!ended&&tunnelTime<=0&&activePilot==KEVIN&&bonusCooldown<=0){bonusTime=3;bonusCooldown=50;fx_play(FX_FALL);return;}if(screen==PREVIEW&&k=='R'){change_screen(PREVIEW);return;}if(k==VK_ESCAPE){if(screen==PREVIEW)change_screen(SELECT);else if(screen!=MENU)change_screen(MENU);else DestroyWindow(wnd);return;}switch(screen){case MENU:if(k==VK_DOWN||k==VK_TAB)focus=(focus+1)%5;if(k==VK_UP)focus=(focus+4)%5;if(k==VK_RETURN)menu_action(focus);break;case SELECT:if(k==VK_LEFT||k=='A')choose(selected-1);if(k==VK_RIGHT||k=='D')choose(selected+1);if(k==VK_TAB)selectFocus=(selectFocus+1)%5;if(k=='1'||k=='2'||k=='3')choose((int)k-'1');if(k==VK_RETURN){if(selectFocus==3)change_screen(MENU);else if(selectFocus==4||selectFocus==selected)change_screen(PREVIEW);else choose(selectFocus);}break;case SETTINGS:if(k==VK_TAB||k==VK_DOWN||k==VK_RIGHT)settingFocus=(settingFocus+1)%7;if(k==VK_UP||k==VK_LEFT)settingFocus=(settingFocus+6)%7;if(k==VK_RETURN||k==VK_SPACE)settings_action(settingFocus);break;case HELP:case CREDITS:if(k==VK_RETURN)change_screen(MENU);break;default:break;}}
static void tick(void){ULONGLONG now=GetTickCount64();float dt=clampf((float)(now-lastTick)/1000.f,0,.05f);lastTick=now;anim+=dt;for(int i=0;i<4;i++)statAnim[i]+=(pilots[selected].stats[i]-statAnim[i])*fminf(dt*9,1);audio_tick();mic_tick();if(screen==PREVIEW&&!ended){float dx=0,dy=0;if(GetForegroundWindow()==wnd){dx=((GetAsyncKeyState('D')|GetAsyncKeyState(VK_RIGHT))&0x8000?1:0)-((GetAsyncKeyState('A')|GetAsyncKeyState(VK_LEFT))&0x8000?1:0);dy=((GetAsyncKeyState('S')|GetAsyncKeyState(VK_DOWN))&0x8000?1:0)-((GetAsyncKeyState('W')|GetAsyncKeyState(VK_UP))&0x8000?1:0);}float len=sqrtf(dx*dx+dy*dy);if(len>1){dx/=len;dy/=len;}float speed=150+pilots[activePilot].stats[0]*1.5f;vx+=(dx*speed-vx)*fminf(dt*7,1);vy+=(dy*speed-vy)*fminf(dt*7,1);px=clampf(px+vx*dt,95,W-95);py=clampf(py+vy*dt,145,610);scroll=fmodf(scroll+dt*(tunnelTime>0?100:stage==3?24:stage==2?35:stage==1?40:48),100000.f);city_tick(dt);}video_tick(dt);InvalidateRect(wnd,NULL,FALSE);}
static void viewport(HWND h,int *x,int *y,int *w,int *hh){RECT r;GetClientRect(h,&r);int cw=r.right,ch=r.bottom;if(cw<=0||ch<=0){*x=*y=*w=*hh=0;return;}*w=cw;*hh=cw*H/W;if(*hh>ch){*hh=ch;*w=ch*W/H;}*x=(cw-*w)/2;*y=(ch-*hh)/2;}
static void update_mouse(HWND h,LPARAM lp){int x,y,w,hh;viewport(h,&x,&y,&w,&hh);if(w<=0||hh<=0){mouseX=mouseY=-1;return;}int mx=GET_X_LPARAM(lp),my=GET_Y_LPARAM(lp);if(mx<x||my<y||mx>=x+w||my>=y+hh){mouseX=mouseY=-1;return;}mouseX=(mx-x)*W/w;mouseY=(my-y)*H/hh;}
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){switch(msg){case WM_TIMER:tick();return 0;case WM_ERASEBKGND:return 1;case WM_MOUSEMOVE:{update_mouse(h,lp);TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0};TrackMouseEvent(&t);return 0;}case WM_MOUSELEAVE:mouseX=mouseY=-1;return 0;case WM_LBUTTONDOWN:update_mouse(h,lp);if(screen==PREVIEW){if(!ended&&tunnelTime<=0){held=1;SetCapture(h);emit_orb();cooldown=.15f;}}else click();return 0;case WM_LBUTTONUP:held=0;if(GetCapture()==h)ReleaseCapture();return 0;case WM_CAPTURECHANGED:case WM_KILLFOCUS:held=0;return 0;case WM_KEYDOWN:if(!(lp&(1L<<30)))key(wp);return 0;case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));if(canvas){int x,y,w,hh;viewport(h,&x,&y,&w,&hh);render();if(w>0&&hh>0){SetStretchBltMode(dc,COLORONCOLOR);int sx=0,sy=0;if(screen==PREVIEW&&shake>0){sx=(int)(sinf(anim*115)*shakePower*w/W);sy=(int)(cosf(anim*93)*shakePower*hh/H);}StretchBlt(dc,x+sx,y+sy,w,hh,canvas,0,0,W,H,SRCCOPY);}}EndPaint(h,&ps);return 0;}case WM_DESTROY:KillTimer(h,1);PostQuitMessage(0);return 0;default:return DefWindowProcA(h,msg,wp,lp);}}
static HFONT font(int size,int weight,int italic){return CreateFontA(-size,0,0,0,weight,italic,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_DONTCARE,"Arial");}
int main(void){HINSTANCE inst=GetModuleHandleA(NULL);HRESULT co=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);if(SUCCEEDED(co))CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,&IID_IWICImagingFactory,(void**)&wic);mfReady=SUCCEEDED(MFStartup(MF_VERSION,MFSTARTUP_FULL));if(!mfReady)fprintf(stderr,"Media Foundation indisponivel; usando PNG.\n");if(!wic)fprintf(stderr,"WIC indisponivel. Usando graficos provisorios.\n");
    pilots[AIRTON].accent=RGB(77,211,245);pilots[KEVIN].accent=RGB(174,198,105);pilots[LUIZ].accent=RGB(244,177,85);
    load_image(&kevinBonus,"assets/Supers/Kevin/Nuke-Kevin.png",1);load_image(&menuBg,"assets/cenarios/menu_bg.png",0);load_image(&cityBg,"assets/cenarios/stage1_city.png",0);load_image(&desertBg,"assets/cenarios/stage2_desert.png",0);load_image(&oceanBg,"assets/cenarios/stage3_ocean.png",0);load_image(&bossBg,"assets/cenarios/boss_stage.png",0);load_image(&tunnelBg,"assets/cenarios/tunnel.png",0);for(int i=0;i<3;i++){char path[100];snprintf(path,sizeof path,"assets/inimigos/City/Enemy-%d.png",i+1);load_image(&cityEnemy[i],path,1);snprintf(path,sizeof path,"assets/inimigos/Desert/Enemy-%d.png",i+1);load_image(&desertEnemy[i],path,1);snprintf(path,sizeof path,"assets/inimigos/Ocean/Enemy-%d.png",i+1);load_image(&oceanEnemy[i],path,1);const char *bossPaths[]={"assets/inimigos/Boss/Nodriza-1.png","assets/inimigos/Boss/Nodriza-2.png","assets/inimigos/Boss/Nodriza-Mae.png"};load_image(&bossEnemy[i],bossPaths[i],1);}for(int i=0;i<3;i++){load_image(&pilots[i].banner,pilots[i].bannerPath,0);load_image(&pilots[i].sprite,pilots[i].shipPath,1);}
    WNDCLASSA wc={0};wc.lpfnWndProc=proc;wc.hInstance=inst;wc.lpszClassName="SkyForceMenuC";wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);if(!RegisterClassA(&wc))return 1;
    RECT r={0,0,W,H};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);wnd=CreateWindowA(wc.lpszClassName,"SKY FORCE - Alien Invasion | Campanha v0.6",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,inst,NULL);if(!wnd)return 1;
    HDC dc=GetDC(wnd);canvas=CreateCompatibleDC(dc);back=CreateCompatibleBitmap(dc,W,H);ReleaseDC(wnd,dc);if(!canvas||!back){DestroyWindow(wnd);return 1;}oldBack=(HBITMAP)SelectObject(canvas,back);
    fontSmall=font(17,FW_NORMAL,0);fontNormal=font(23,FW_NORMAL,0);fontMedium=font(25,FW_BOLD,0);fontLarge=font(37,FW_BOLD,0);fontTitle=font(83,FW_HEAVY,1);
    for(int i=0;i<4;i++)statAnim[i]=pilots[selected].stats[i];fx_init();audio_start();lastTick=GetTickCount64();SetTimer(wnd,1,16,NULL);ShowWindow(wnd,SW_SHOW);UpdateWindow(wnd);
    MSG msg;BOOL result;while((result=GetMessageA(&msg,NULL,0,0))>0){TranslateMessage(&msg);DispatchMessageA(&msg);}
    video_close();if(mfReady)MFShutdown();mic_stop();audio_stop();fx_close();free_image(&kevinBonus);for(int i=0;i<3;i++){free_image(&pilots[i].banner);free_image(&pilots[i].sprite);}free_image(&menuBg);free_image(&cityBg);free_image(&desertBg);free_image(&oceanBg);free_image(&bossBg);free_image(&tunnelBg);for(int i=0;i<3;i++){free_image(&cityEnemy[i]);free_image(&desertEnemy[i]);free_image(&oceanEnemy[i]);free_image(&bossEnemy[i]);}if(wic)IWICImagingFactory_Release(wic);if(SUCCEEDED(co))CoUninitialize();SelectObject(canvas,oldBack);DeleteObject(back);DeleteDC(canvas);DeleteObject(fontSmall);DeleteObject(fontNormal);DeleteObject(fontMedium);DeleteObject(fontLarge);DeleteObject(fontTitle);return result<0?1:0;
}
