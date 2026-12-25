import { NodeController, FrameNode, UIContext } from '@kit.ArkUI';
import { PathShape, RectShape } from '@ohos.arkui.shape';
import { CustomElementHost, CustomElementView, CustomElementMountInfo, customElementMountInfo, canReuseCustomElementHost } from './CustomElement';
import { playbackClipPath } from './PlaybackState';

class CustomElementController extends NodeController {
  private element:CustomElementHost|null=null;
  private mount:CustomElementMountInfo|null=null;
  private product:CustomElementView|null=null;
  setElement(next:CustomElementHost):boolean {
    const mount=customElementMountInfo(next.productToken);
    const reusable=this.product!==null&&this.element!==null&&this.mount!==null&&canReuseCustomElementHost(this.element,next,this.mount,mount);
    this.element=next;this.mount=mount;return !reusable;
  }
  makeNode(context:UIContext):FrameNode|null {
    if(this.element===null||this.mount===null)return null;
    this.release();this.product=this.mount.factory(context,this.element);return this.product.node;
  }
  release():void {this.product?.dispose();this.product=null;}
}

/** One deferred host node. Markline owns the Markdown child below its hole. */
@ComponentV2
export struct MarklineCustomElementHost {
  @Require @Param info:CustomElementHost;
  @Param originX:number=0;
  @Param originY:number=0;
  @Param revealEnabled:boolean=false;
  @Param revealClips:Float64Array=new Float64Array();
  private controller:CustomElementController=new CustomElementController();
  aboutToAppear():void {this.controller.setElement(this.info);}
  aboutToDisappear():void {this.controller.release();}
  @Monitor('info')
  private changed():void {if(this.controller.setElement(this.info))this.controller.rebuild();}

  private chromeShape():PathShape {
    const scale=this.getUIContext().vp2px(1);
    const r=this.info.rect,b=this.info.markdownRect;
    const outer='M0 0H'+r.width*scale+'V'+r.height*scale+'H0Z';
    const inner=b.width>0&&b.height>0?'M'+b.x*scale+' '+b.y*scale+'V'+(b.y+b.height)*scale+'H'+(b.x+b.width)*scale+'V'+b.y*scale+'Z':'';
    return new PathShape({commands:outer+inner});
  }
  private regions():Rectangle[] {
    const r=this.info.rect,b=this.info.markdownRect;
    if(b.width<=0||b.height<=0)return [{x:0,y:0,width:r.width,height:r.height}];
    return [{x:0,y:0,width:r.width,height:b.y},
      {x:0,y:b.y+b.height,width:r.width,height:r.height-b.y-b.height},
      {x:0,y:b.y,width:b.x,height:b.height},
      {x:b.x+b.width,y:b.y,width:r.width-b.x-b.width,height:b.height}];
  }
  private revealShape():PathShape|RectShape {
    const r=this.info.rect;
    return this.revealEnabled?new PathShape({commands:playbackClipPath(this.revealClips,r.x,r.y,r.width,r.height,this.getUIContext().vp2px(1))}):
      new RectShape({width:r.width,height:r.height});
  }
  build() {
    Stack({alignContent:Alignment.TopStart}) {
      NodeContainer(this.controller).width(this.info.rect.width).height(this.info.rect.height)
        .clipShape(this.chromeShape()).responseRegion(this.regions())
    }.width(this.info.rect.width).height(this.info.rect.height).clip(true).clipShape(this.revealShape())
      .position({x:this.info.rect.x-this.originX,y:this.info.rect.y-this.originY})
      .hitTestBehavior(this.revealEnabled?HitTestMode.None:HitTestMode.Default)
      .accessibilityLevel(this.revealEnabled?'no-hide-descendants':'auto')
  }
}
