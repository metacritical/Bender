# AI-authored port of the Bender Benchmarks Game nbody algorithm.
using Printf
const SOLAR_MASS = 4.0 * 3.141592653589793 * 3.141592653589793
const DAYS = 365.24
function energy(x,y,z,vx,vy,vz,m)
    e = 0.0
    for i in 1:5
        e += 0.5*m[i]*(vx[i]*vx[i]+vy[i]*vy[i]+vz[i]*vz[i])
        for j in i+1:5
            dx=x[i]-x[j]; dy=y[i]-y[j]; dz=z[i]-z[j]
            e -= m[i]*m[j]/sqrt(dx*dx+dy*dy+dz*dz)
        end
    end
    e
end
function game_main(n::Int)
    x=[0.0,4.8414314424647209,8.34336671824457987,12.894369562139131,15.3796971148509165]
    y=[0.0,-1.16032004402742839,4.12479856412430479,-15.1111514016986312,-25.9193146099879641]
    z=[0.0,-0.103622044471123109,-0.403523417114321381,-0.223307578892655734,0.179258772950371181]
    vx=[0.0,1.66007664274403694e-3*DAYS,-2.76742510726862411e-3*DAYS,2.96460137564761618e-3*DAYS,2.68067772490389322e-3*DAYS]
    vy=[0.0,7.69901118419740425e-3*DAYS,4.99852801234917238e-3*DAYS,2.37847173959480950e-3*DAYS,1.62824170038242295e-3*DAYS]
    vz=[0.0,-6.90460016972063023e-5*DAYS,2.30417297573763929e-5*DAYS,-2.96589568540237556e-5*DAYS,-9.51592254519715870e-5*DAYS]
    m=[SOLAR_MASS,9.54791938424326609e-4*SOLAR_MASS,2.85885980666130812e-4*SOLAR_MASS,4.36624404335156298e-5*SOLAR_MASS,5.15138902046611451e-5*SOLAR_MASS]
    px=0.0; py=0.0; pz=0.0
    for i in 1:5
        px+=vx[i]*m[i]; py+=vy[i]*m[i]; pz+=vz[i]*m[i]
    end
    vx[1]=-px/SOLAR_MASS; vy[1]=-py/SOLAR_MASS; vz[1]=-pz/SOLAR_MASS
    @printf("%.9f\n",energy(x,y,z,vx,vy,vz,m))
    for _ in 1:n
        for i in 1:5, j in i+1:5
            dx=x[i]-x[j]; dy=y[i]-y[j]; dz=z[i]-z[j]
            dsq=dx*dx+dy*dy+dz*dz; mag=0.01/(dsq*sqrt(dsq))
            vx[i]-=dx*m[j]*mag; vy[i]-=dy*m[j]*mag; vz[i]-=dz*m[j]*mag
            vx[j]+=dx*m[i]*mag; vy[j]+=dy*m[i]*mag; vz[j]+=dz*m[i]*mag
        end
        for i in 1:5
            x[i]+=0.01*vx[i]; y[i]+=0.01*vy[i]; z[i]+=0.01*vz[i]
        end
    end
    @printf("%.9f\n",energy(x,y,z,vx,vy,vz,m))
end
if abspath(PROGRAM_FILE) == @__FILE__
    game_main(isempty(ARGS) ? 1000 : parse(Int, ARGS[1]))
end
