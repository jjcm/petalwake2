// The winged seal from the courier's satchel. Run from the project root with
// swift Tools/Icon.swift. ImageIO and Core Graphics work without a window.
import Foundation
import CoreGraphics
import ImageIO

let folder = URL(fileURLWithPath:"Build/Mac/Resources/Assets.xcassets",isDirectory:true)
let catalog = folder.appendingPathComponent("AppIcon.appiconset",isDirectory:true)
let space = CGColorSpace(name:CGColorSpace.sRGB)!
func rgb(_ hex: Int, _ alpha: CGFloat = 1) -> CGColor {
    let components = [16,8,0].map{ CGFloat((hex >> $0) & 255) / 255 }
    return CGColor(colorSpace:space, components:components + [alpha])!
}
func pt(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x:x,y:y) }
func shape(_ data: [[Double]]) -> CGPath {
    let path = CGMutablePath()
    for a in data {
        switch a.count {
        case 6: path.addCurve(to:pt(a[4],a[5]),control1:pt(a[0],a[1]),control2:pt(a[2],a[3]))
        case 4: path.addQuadCurve(to:pt(a[2],a[3]),control:pt(a[0],a[1]))
        default: if path.isEmpty { path.move(to:pt(a[0],a[1])) }
                 else { path.addLine(to:pt(a[0],a[1])) }
        }
    }
    return path
}
func paint(_ c: CGContext, small: Bool) {
    func fill(_ p: CGPath,_ color: Int,_ alpha: CGFloat = 1) {
        c.setFillColor(rgb(color,alpha)); c.addPath(p); c.fillPath()
    }
    func stroke(_ p: CGPath,_ color: Int,_ width: CGFloat,_ alpha: CGFloat = 1) {
        c.setStrokeColor(rgb(color,alpha)); c.setLineWidth(width)
        c.addPath(p); c.strokePath()
    }
    func light(_ p: CGPath, _ colors: [Int], _ a: CGPoint, _ b: CGPoint) {
        c.saveGState(); c.addPath(p); c.clip()
        let gradient = CGGradient(colorsSpace:space,colors:colors.map{rgb($0)} as CFArray,locations:nil)!
        c.drawLinearGradient(gradient,start:a,end:b,options:[.drawsBeforeStartLocation,.drawsAfterEndLocation])
        c.restoreGState()
    }
    func four(_ x: Double,_ y: Double,_ w: Double,_ h: Double) -> CGPath {
        return shape([[x,y-h],[x+w*0.14,y-h*0.14,x+w,y],[x+w*0.14,y+h*0.14,x,y+h],
                      [x-w*0.14,y+h*0.14,x-w,y],[x-w*0.14,y-h*0.14,x,y-h]])
    }
    func disc(_ x: Double,_ y: Double,_ r: Double) -> CGPath {
        return CGPath(ellipseIn:CGRect(x:x-r,y:y-r,width:r*2,height:r*2),transform:nil)
    }
    c.setLineJoin(.round); c.setLineCap(.round)
    let outer = shape([[513,100],[741,100],[881,100,924,142,924,280],
        [924,744],[924,882,881,924,741,924],[283,924],[143,924,100,882,100,744],
        [100,280],[100,142,143,100,283,100],[513,100]])
    c.saveGState()
    c.setShadow(offset:CGSize(width:0,height:-12),blur:23,color:rgb(0x061e36,0.34))
    fill(outer,0x072943); c.restoreGState()
    light(outer,[0x257994,0x164662,0x102541],pt(400,91),pt(640,924))
    c.saveGState(); c.addPath(outer); c.clip()
    let glow = CGGradient(colorsSpace:space,colors:[rgb(0x64e9cb,0.37),rgb(0x36cbbd,0)] as CFArray,locations:nil)!
    c.drawRadialGradient(glow,startCenter:pt(466,429),startRadius:30,endCenter:pt(466,429),endRadius:449,options:[])
    // The alpine silhouette and two passes of the broom through the valley.
    let alps = shape([[90,548],[233,467],[373,535],[440,486],[669,592],[843,485],[966,559],[946,950],[93,953]])
    light(alps,[0x24627b,0x112f49],pt(399,495),pt(399,771))
    let foothills=shape([[83,606],[356,770,576,681,945,598],[945,968],[83,954]])
    light(foothills,[0x184259,0x0e213d],pt(522,608),pt(574,886))
    fill(shape([[96,729],[405,789,879,718,926,487],[940,537],[800,746,402,802,96,729]]),0x85dfcf,0.39)
    fill(shape([[161,798],[329,823,691,805,885,658],[752,790,364,847,161,798]]),0x7ee7c5,0.27)
    c.restoreGState()
    stroke(outer,0x8be6dd,small ? 4:2,0.57)
    c.saveGState(); c.translateBy(x:512,y:507); c.rotate(by:-0.15)
    for sign in [-1.0,1.0] {
        c.saveGState(); c.scaleBy(x:sign,y:1)
        let feathers=[
            [[134.0,-52],[224,-118,270,-82,358,-159],[359,-39,260,-57,146,16]],
            [[139.0,0],[224,-38,285,-45,326,-60],[302,14,234,19,151,61]],
            [[139.0,44],[189,18,240,20,279,5],[242,71,193,75,134,94]]
        ]
        for (j,segments) in feathers.enumerated() {
            let plume=shape(segments)
            let rise=Double(j)*70
            c.saveGState(); c.translateBy(x:0,y:9); fill(plume,0xaa541c); c.restoreGState()
            light(plume,[0xfffae3,0xffcd56,0xd88025],pt(283,-119+rise),pt(256,19+rise))
            stroke(shape(Array(segments.prefix(2))),0xfff1ad,small ? 0:4)
        }
        c.restoreGState()
    }
    let letter=CGPath(roundedRect:CGRect(x:-184,y:-111,width:368,height:243),cornerWidth:23,cornerHeight:23,transform:nil)
    c.saveGState(); c.setShadow(offset:CGSize(width:0,height:-15),blur:25,color:rgb(0x031126,0.59))
    fill(letter,0xc87029); c.restoreGState()
    c.saveGState(); c.translateBy(x:0,y:-9)
    light(letter,[0xfff7d5,0xffcf7a,0xef9f34],pt(-84,-119),pt(81,140))
    c.saveGState(); c.addPath(letter); c.clip()
    let hem=shape([[-185,126],[-12,-3],[13,-3],[185,126]])
    stroke(hem,0xa45623,small ? 14:8,0.8)
    let bottom=shape([[-182,135],[-10,1],[10,1],[182,135]])
    light(bottom,[0xfff5c1,0xffc654],pt(0,4),pt(0,132))
    let flap=shape([[-188,-101],[-21,29],[0,47,21,29],[188,-101],[196,-130],[-196,-130]])
    c.saveGState(); c.translateBy(x:0,y:8); stroke(flap,0x804419,small ? 24:12,0.85); c.restoreGState()
    light(flap,[0xfffced,0xffdfa1],pt(-12,-111),pt(19,27))
    c.restoreGState(); stroke(letter,0xffec9c,4,0.92)
    let wax=disc(0,30,small ? 61:51)
    c.saveGState(); c.setShadow(offset:CGSize(width:2,height:-6),blur:9,color:rgb(0x732519,0.68))
    fill(wax,0x922628); c.restoreGState()
    light(wax,[0xff7950,0xd74026,0x97182a],pt(-15,-17),pt(16,78))
    if !small {
        stroke(disc(0,30,39),0x9c2119,4,0.56); stroke(disc(0,32,38),0xffba7d,2,0.6)
        fill(four(0,30,25,30),0xffcb71)
    }
    c.restoreGState()
    c.restoreGState()
    fill(four(452,265,51,72),0xfff3bc)
    if !small {
        fill(four(359,326,21,32),0xffc356); fill(four(560,228,14,21),0xffec91)
        fill(four(725,668,18,27),0xffeea3); fill(four(235,678,15,19),0x90ecdd)
    }
}

func render(_ size: Int, to url: URL) throws {
    func context(_ w: Int) -> CGContext {
        return CGContext(data:nil,width:w,height:w,bitsPerComponent:8,bytesPerRow:0,space:space,
                         bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!
    }
    let n=max(256,size*2)
    let c=context(n); c.translateBy(x:0,y:CGFloat(n)); c.scaleBy(x:CGFloat(n)/1024,y:-CGFloat(n)/1024)
    paint(c,small:size<=48)
    let out=context(size); out.interpolationQuality = .high
    out.draw(c.makeImage()!,in:CGRect(x:0,y:0,width:size,height:size))
    let png=CGImageDestinationCreateWithURL(url as CFURL,"public.png" as CFString,1,nil)!
    CGImageDestinationAddImage(png,out.makeImage()!,nil)
    precondition(CGImageDestinationFinalize(png))
}
try FileManager.default.createDirectory(at:catalog,withIntermediateDirectories:true)
var images=[[String:String]]()
for size in [16,32,128,256,512] {
    for scale in [1,2] {
        let dim="\(size)x\(size)",suffix=scale>1 ? "@2x":""
        let name="Petalwake-\(dim)\(suffix).png"
        try render(size*scale,to:catalog.appendingPathComponent(name))
        images.append(["idiom":"mac","size":dim,"scale":"\(scale)x","filename":name])
    }
}
let info:[String:Any]=["version":1,"author":"xcode"]
for (url,data) in [(folder,["info":info] as [String:Any]),(catalog,["info":info,"images":images])] {
    try JSONSerialization.data(withJSONObject:data,options:[.prettyPrinted,.sortedKeys])
        .write(to:url.appendingPathComponent("Contents.json"))
}
