#version 300 es
precision highp float;
uniform sampler2D hdr;
out vec4 display;
void main(){
    vec3 x = max(vec3(0.), texelFetch(hdr,ivec2(gl_FragCoord.xy),0).rgb - 0.0012);
    vec3 filmic = x*(2.51*x+0.03)/(x*(2.43*x+0.59)+0.14);
    display = vec4(sqrt(clamp(filmic,0.,1.)),1.);
}
