import { UIContext, FrameNode } from '@kit.ArkUI';
import native, { NativeHandle, NativeCustomElementDefinition, CustomElementEvent, CustomElementRequest,
  CustomElementLayout, CustomElementResult, CustomElementHost, CustomElementSize, CustomElementRect,
  BuildOptions as NativeBuildOptions, LayoutStyle } from 'libmarkline.so';

export { CustomElementRequest, CustomElementHost, CustomElementSize, CustomElementRect };
export enum CustomElementKind { Tag=0, Image=1, LaTeX=2 }
export enum CustomElementStructure { Inline=0, Block=1, MarkdownContainer=2 }
export enum CustomElementStatus { Ready=0, Pending=1, Unsupported=2, Failed=3, Cancelled=4 }

export class CustomElementDeclaration {
  readonly handled:boolean;
  readonly markdownIdentifier:string;
  readonly markdownSource:string;
  constructor(handled:boolean=true,markdownIdentifier:string='',markdownSource:string='') {
    this.handled=handled;this.markdownIdentifier=markdownIdentifier;this.markdownSource=markdownSource;
  }
}
export class CustomElementView {
  readonly node:FrameNode;
  private readonly release:()=>void;
  constructor(node:FrameNode,release:()=>void) {this.node=node;this.release=release;}
  dispose():void {this.release();}
}
export type CustomElementViewFactory=(context:UIContext,element:CustomElementHost)=>CustomElementView;

/** Immutable dimensions and owned PNG, or a deferred UI-thread factory. */
export class PreparedCustomElement {
  readonly size:CustomElementSize;
  readonly markdownRect:CustomElementRect;
  readonly accessibilityText:string;
  readonly revision:number;
  private readonly png:ArrayBuffer|null;
  readonly viewFactory:CustomElementViewFactory|null;
  private constructor(size:CustomElementSize,png:ArrayBuffer|null,factory:CustomElementViewFactory|null,
    markdownRect:CustomElementRect,accessibilityText:string,revision:number) {
    this.size={width:size.width,height:size.height,depth:size.depth};this.markdownRect={x:markdownRect.x,y:markdownRect.y,width:markdownRect.width,height:markdownRect.height};
    this.png=png===null?null:png.slice(0);this.viewFactory=factory;this.accessibilityText=accessibilityText;this.revision=revision;
  }
  static drawable(size:CustomElementSize,png:ArrayBuffer,markdownRect:CustomElementRect={x:0,y:0,width:0,height:0},accessibilityText:string='',revision:number=0):PreparedCustomElement {
    return new PreparedCustomElement(size,png,null,markdownRect,accessibilityText,revision);
  }
  static hostedView(size:CustomElementSize,factory:CustomElementViewFactory,markdownRect:CustomElementRect={x:0,y:0,width:0,height:0},accessibilityText:string='',revision:number=0):PreparedCustomElement {
    return new PreparedCustomElement(size,null,factory,markdownRect,accessibilityText,revision);
  }
  copyPng():ArrayBuffer|null {return this.png===null?null:this.png.slice(0);}
}
export class CustomElementPreparation {
  readonly status:CustomElementStatus;
  readonly element:PreparedCustomElement|null;
  constructor(status:CustomElementStatus,element:PreparedCustomElement|null=null) {this.status=status;this.element=element;}
}

/** The measurement function expires when preparation completes. */
export class CustomElementContext {
  readonly layout:CustomElementLayout;
  private active:boolean=true;
  private readonly measure:(width:number)=>Promise<number>;
  constructor(layout:CustomElementLayout,measure:(width:number)=>Promise<number>) {this.layout=layout;this.measure=measure;}
  measureMarkdown(width:number):Promise<number> {
    if(!this.active||this.layout.canMeasure===0) throw new Error('Markdown measurement is unavailable or expired');
    return this.measure(width);
  }
  expire():void {this.active=false;}
}
export class CustomElementProvider {
  readonly prepare:(request:CustomElementRequest,context:CustomElementContext)=>CustomElementPreparation|Promise<CustomElementPreparation>;
  readonly declare:((request:CustomElementRequest)=>CustomElementDeclaration|Promise<CustomElementDeclaration>)|null;
  constructor(prepare:(request:CustomElementRequest,context:CustomElementContext)=>CustomElementPreparation|Promise<CustomElementPreparation>,
    declare:((request:CustomElementRequest)=>CustomElementDeclaration|Promise<CustomElementDeclaration>)|null=null) {this.prepare=prepare;this.declare=declare;}
}
export class CustomElementRegistration {
  readonly kind:CustomElementKind;
  readonly tag:string;
  readonly structure:CustomElementStructure;
  readonly provider:CustomElementProvider;
  readonly cacheImage:boolean;
  readonly cacheLatex:boolean;
  private constructor(kind:CustomElementKind,tag:string,structure:CustomElementStructure,provider:CustomElementProvider,cacheImage:boolean=false,cacheLatex:boolean=false) {
    this.kind=kind;this.tag=tag;this.structure=structure;this.provider=provider;this.cacheImage=cacheImage;this.cacheLatex=cacheLatex;
  }
  static tag(tag:string,provider:CustomElementProvider,structure:CustomElementStructure=CustomElementStructure.Inline):CustomElementRegistration {return new CustomElementRegistration(CustomElementKind.Tag,tag,structure,provider);}
  static image(provider:CustomElementProvider):CustomElementRegistration {return new CustomElementRegistration(CustomElementKind.Image,'',CustomElementStructure.Inline,provider);}
  /** Opt in only for deterministic hosted images. Replace the registration when external inputs change. */
  static cachedImage(provider:CustomElementProvider):CustomElementRegistration {
    return new CustomElementRegistration(CustomElementKind.Image,'',CustomElementStructure.Inline,provider,true);
  }
  /** Only deterministic hosted formulas. Their views may be disposed offscreen and
   * recreated on return. Change registrations when external inputs change. */
  static cachedLatex(provider:CustomElementProvider):CustomElementRegistration {
    return new CustomElementRegistration(CustomElementKind.LaTeX,'',CustomElementStructure.Inline,provider,false,true);
  }
  static latex(provider:CustomElementProvider):CustomElementRegistration {return new CustomElementRegistration(CustomElementKind.LaTeX,'',CustomElementStructure.Inline,provider);}
}
export interface BuildOptions {
  width:number;fontSize?:number;lineHeightMultiple?:number;fontFamily?:string;fontStyle?:number;
  alignment?:number;rightToLeft?:boolean;enableMath?:boolean;layoutStyle?:LayoutStyle;
  foregroundColor?:number;backgroundColor?:number;rasterScale?:number;
  customElements?:CustomElementRegistration[];
}
class PendingMeasurement {
  readonly resolve:(height:number)=>void;
  readonly reject:(error:Error)=>void;
  constructor(resolve:(height:number)=>void,reject:(error:Error)=>void) {this.resolve=resolve;this.reject=reject;}
}
export class CustomElementMountInfo {
  readonly provider:CustomElementProvider;
  readonly layout:CustomElementLayout;
  readonly factory:CustomElementViewFactory;
  readonly viewportFormula:boolean;
  constructor(provider:CustomElementProvider,layout:CustomElementLayout,factory:CustomElementViewFactory,viewportFormula:boolean=false) {
    this.provider=provider;this.layout=layout;this.factory=factory;this.viewportFormula=viewportFormula;
  }
}
const factories=new Map<number,CustomElementMountInfo>();
let nextToken:number=1;
export function customElementMountInfo(token:number):CustomElementMountInfo {
  const info=factories.get(token);if(info===undefined)throw new Error('CustomElement product has expired');return info;
}
// Composite elements can own arbitrary nested content. Only opt-in,
// leaf formula views may be reconstructed as the viewport moves.
export function isViewportFormula(host: CustomElementHost): boolean {
  return host.request.kind === CustomElementKind.LaTeX &&
    (host.markdownRect.width <= 0 || host.markdownRect.height <= 0) &&
    factories.get(host.productToken)?.viewportFormula === true;
}
export function canReuseCustomElementHost(left:CustomElementHost,right:CustomElementHost,a:CustomElementMountInfo,b:CustomElementMountInfo):boolean {
  if(left===right&&a===b)return true;
  if(a.provider!==b.provider||left.revision!==right.revision)return false;
  const x=left.request,y=right.request;
  if(x.kind!==y.kind||x.tag!==y.tag||x.structure!==y.structure||x.identifier!==y.identifier||x.body!==y.body)return false;
  const keys=Object.keys(x.attributes);if(keys.length!==Object.keys(y.attributes).length)return false;
  for(const key of keys)if(x.attributes[key]!==y.attributes[key])return false;
  if(left.size.width!==right.size.width||left.size.height!==right.size.height||left.size.depth!==right.size.depth)return false;
  const r=left.markdownRect,s=right.markdownRect;
  if(r.x!==s.x||r.y!==s.y||r.width!==s.width||r.height!==s.height)return false;
  const c=a.layout,d=b.layout;
  return c.minWidth===d.minWidth&&c.maxWidth===d.maxWidth&&c.minHeight===d.minHeight&&c.maxHeight===d.maxHeight&&
    c.fontFamily===d.fontFamily&&c.fontSize===d.fontSize&&c.fontStyle===d.fontStyle&&c.rasterScale===d.rasterScale&&
    c.foreground===d.foreground&&c.background===d.background;
}

function definition(registration:CustomElementRegistration):NativeCustomElementDefinition {
  const provider=registration.provider;
  const pending=new Map<number,PendingMeasurement>();
  let nextMeasure:number=1;
  const dispatch=async(handle:NativeHandle|undefined,event:CustomElementEvent):Promise<void>=> {
    if(event.operation===3) {factories.delete(event.productToken);return;}
    if(event.operation===2) {
      const measurement=pending.get(event.measureId);pending.delete(event.measureId);
      if(measurement!==undefined) {if(event.measureStatus===0)measurement.resolve(event.measureHeight);else measurement.reject(new Error('Markdown measurement failed'));}
      return;
    }
    if(handle===undefined) return;
    try {
      if(event.operation===0) {
        const declaration=await provider.declare!(event.request);
        native.completeCustomElement(handle,0,{handled:declaration.handled?1:0,markdownIdentifier:declaration.markdownIdentifier,markdownSource:declaration.markdownSource});
      } else {
        const context=new CustomElementContext(event.context,(width:number):Promise<number>=>new Promise<number>((resolve,reject)=> {
          const id=nextMeasure++;pending.set(id,new PendingMeasurement(resolve,reject));
          try {native.measureCustomElement(handle,id,width);} catch(error) {pending.delete(id);reject(error as Error);}
        }));
        let preparation:CustomElementPreparation;
        try {preparation=await provider.prepare(event.request,context);} finally {context.expire();}
        const product=preparation.element;
        const result:CustomElementResult={status:preparation.status};
        if(product!==null) {
          result.size=product.size;result.markdownRect=product.markdownRect;result.accessibilityText=product.accessibilityText;result.revision=product.revision;
          const png=product.copyPng();
          if(png!==null) {result.presentation=0;result.png=png;}
          else {const token=nextToken++;factories.set(token,new CustomElementMountInfo(provider,event.context,product.viewFactory!,registration.cacheLatex));result.presentation=1;result.productToken=token;}
        }
        native.completeCustomElement(handle,0,result);
      }
    } catch(error) {try {native.completeCustomElement(handle,7);} catch(_) {}}
  };
  return {kind:registration.kind,structure:registration.structure,tag:registration.tag,flags:(provider.declare===null?0:1)|(registration.cacheImage?4:0)|(registration.cacheLatex?8:0),
    dispatch:(handle:NativeHandle|undefined,event:CustomElementEvent):void=> {dispatch(handle,event);}};
}
export function customElementDefinitions(registrations:CustomElementRegistration[]):NativeCustomElementDefinition[] {
  return registrations.map((registration:CustomElementRegistration):NativeCustomElementDefinition=>definition(registration));
}
export function customElementOptions(options:BuildOptions):NativeBuildOptions {
  return {width:options.width,fontSize:options.fontSize,lineHeightMultiple:options.lineHeightMultiple,fontFamily:options.fontFamily,
    fontStyle:options.fontStyle,alignment:options.alignment,rightToLeft:options.rightToLeft,enableMath:options.enableMath,layoutStyle:options.layoutStyle,
    foregroundColor:options.foregroundColor,backgroundColor:options.backgroundColor,rasterScale:options.rasterScale,
    customElements:customElementDefinitions(options.customElements??[])};
}
