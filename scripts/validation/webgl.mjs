// Standalone portable check of the display transform. Production images are
// ray traced by the C++ application; this diagnostic has no browser packages.
import { readFileSync, writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { spawnSync } from 'node:child_process';

function check(fragment) {
  const canvas = document.createElement('canvas');
  canvas.width = 4;
  canvas.height = 1;
  const gl = canvas.getContext('webgl2', {antialias:false, preserveDrawingBuffer:true});
  if (!gl) throw Error('Cannot get a WebGL 2 context');
  const dbg = gl.getExtension('WEBGL_debug_renderer_info');
  const driver = gl.getParameter(dbg ? dbg.UNMASKED_RENDERER_WEBGL : gl.RENDERER);
  if (!/SwiftShader/i.test(driver)) throw Error('Expected software renderer, got ' + driver);
  const program = gl.createProgram();
  function attach(type, src) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader,src); gl.compileShader(shader);
    if (!gl.getShaderParameter(shader,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
    gl.attachShader(program,shader);
  }
  attach(gl.VERTEX_SHADER,`#version 300 es
    void main(){
      vec2 xy=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
      gl_Position=vec4(2.*xy-1.,0.,1.);
    }`);
  attach(gl.FRAGMENT_SHADER,fragment);
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
  gl.useProgram(program);
  const ramp = [0,0.05,0.18,4];
  gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
  gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA32F,4,1,0,gl.RGBA,gl.FLOAT,
    new Float32Array(ramp.flatMap(x=>[x,x,x,1])));
  gl.drawArrays(gl.TRIANGLES,0,3);
  const pixels = new Uint8Array(16);
  gl.readPixels(0,0,4,1,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
  const levels = ramp.map((_,i)=>pixels[i*4]);
  if (gl.getError()!==gl.NO_ERROR || levels[0]!==0 || levels[1]<40 || levels[1]>=levels[2] || levels[3]<245)
    throw Error('Invalid display transform ' + levels);
  return {driver,levels};
}

const folder = mkdtempSync(join(tmpdir(),'film-check-'));
try {
  const html = join(folder,'test.html');
  const shader = readFileSync('src/shaders/display.frag','utf8');
  writeFileSync(html,`<!doctype html><body><script>try {
    const result = (${check.toString()})(${JSON.stringify(shader)});
    document.body.textContent = 'WEBGL_OK '+JSON.stringify(result);
  } catch(e) {document.body.textContent = String(e);}</script></body>`);
  const result = spawnSync('google-chrome',[
    '--headless','--no-first-run','--disable-background-networking','--disable-dev-shm-usage',
    '--enable-unsafe-swiftshader','--use-gl=angle','--use-angle=swiftshader',
    '--user-data-dir='+join(folder,'profile'),'--dump-dom',pathToFileURL(html).href
  ],{encoding:'utf8',timeout:40000});
  if (result.error) throw result.error;
  const summary = result.stdout.match(/<body>WEBGL_OK ([^<]+)/);
  if (result.status!==0 || !summary) throw Error(result.stdout.slice(-800)+result.stderr.slice(-800));
  console.log('Headless Chromium WebGL 2 & GLSL ES 3.00:',summary[1]);
} finally {
  rmSync(folder,{recursive:true,force:true});
}
