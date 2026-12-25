import { BuilderNode, UIContext } from '@kit.ArkUI';
import { CustomElementHost, CustomElementView, CustomElementViewFactory, CustomElementProvider, CustomElementRegistration,
  CustomElementPreparation, CustomElementDeclaration, CustomElementContext, CustomElementStatus, CustomElementStructure,
  CustomElementSize, CustomElementRequest, PreparedCustomElement, LayoutInsets } from 'markline';

export enum DemoContainerSlot { Top, Bottom, Left, Right }
class DemoHostParams {
  readonly host:CustomElementHost;
  readonly content:(host:CustomElementHost)=>void;
  constructor(host:CustomElementHost,content:(host:CustomElementHost)=>void) {this.host=host;this.content=content;}
}
@ComponentV2
struct DemoHostedRoot {
  @Require @Param info:CustomElementHost;
  @BuilderParam content:(host:CustomElementHost)=>void;
  build() {this.content(this.info)}
}
@Builder function demoHost(params:DemoHostParams) {DemoHostedRoot({info:params.host,content:params.content})}
export function demoFactory(builder:(host:CustomElementHost)=>void):CustomElementViewFactory {
  return (context:UIContext,host:CustomElementHost):CustomElementView=> {
    const node=new BuilderNode<[DemoHostParams]>(context);node.build(wrapBuilder(demoHost),new DemoHostParams(host,builder));
    const frame=node.getFrameNode();
    if(frame===null) {node.dispose();throw new Error('Business builder did not produce a view');}
    return new CustomElementView(frame,():void=>node.dispose());
  };
}

@Builder
function demoBadge(host:CustomElementHost) {
  Text(host.request.attributes['content']??'原生状态标签').fontSize(13).fontColor('#14634d').backgroundColor('#d9f3e8').borderRadius(4).width('100%').height('100%').textAlign(TextAlign.Center)
}
export function demoBadgeElement(tag:string,size:CustomElementSize,factory:CustomElementViewFactory=demoFactory(demoBadge)):CustomElementRegistration {
  return CustomElementRegistration.tag(tag,new CustomElementProvider((_request:CustomElementRequest,_context:CustomElementContext):CustomElementPreparation=>
    new CustomElementPreparation(CustomElementStatus.Ready,PreparedCustomElement.hostedView(size,factory))));
}
export function demoCardElement(markdown:string,insets:LayoutInsets,factory:CustomElementViewFactory):CustomElementRegistration {
  return CustomElementRegistration.tag('business-card',new CustomElementProvider(async(_request:CustomElementRequest,context:CustomElementContext):Promise<CustomElementPreparation>=> {
    const width=context.layout.maxWidth>0?context.layout.maxWidth:320;
    const top=insets.top??0,left=insets.left??0,bottom=insets.bottom??0,right=insets.right??0;
    const inside=width-left-right;
    const height=await context.measureMarkdown(inside);
    return new CustomElementPreparation(CustomElementStatus.Ready,PreparedCustomElement.hostedView({width:width,height:top+height+bottom,depth:0},factory,
      {x:left,y:top,width:inside,height:height}));
  },(_request:CustomElementRequest):CustomElementDeclaration=>new CustomElementDeclaration(true,'description',markdown)),CustomElementStructure.MarkdownContainer);
}
