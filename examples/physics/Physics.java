import org.jbox2d.collision.shapes.PolygonShape;
import org.jbox2d.collision.shapes.CircleShape;
import org.jbox2d.common.Vec2;
import org.jbox2d.dynamics.Body;
import org.jbox2d.dynamics.BodyDef;
import org.jbox2d.dynamics.BodyType;
import org.jbox2d.dynamics.FixtureDef;
import org.jbox2d.dynamics.World;

public class Physics {
    public static void main(String[] args) {
        World world = new World(new Vec2(0f, -10f));
        BodyDef groundDef = new BodyDef();
        groundDef.position.set(0f, -1f);
        Body ground = world.createBody(groundDef);
        PolygonShape groundShape = new PolygonShape();
        groundShape.setAsBox(50f, 1f);
        FixtureDef fd = new FixtureDef();
        fd.shape = groundShape;
        fd.density = 0f;
        ground.createFixture(fd);

        for (int i = 0; i < 12; i++) {
            BodyDef bd = new BodyDef();
            bd.type = BodyType.DYNAMIC;
            bd.position.set(-4f + i * 0.7f, 6f + i * 1.1f);
            Body body = world.createBody(bd);
            if (i % 3 == 0) {
                CircleShape cs = new CircleShape();
                cs.m_radius = 0.35f;
                FixtureDef f = new FixtureDef();
                f.shape = cs;
                f.density = 1f;
                f.friction = 0.3f;
                body.createFixture(f);
            } else {
                PolygonShape ps = new PolygonShape();
                ps.setAsBox(0.3f, 0.3f);
                FixtureDef f = new FixtureDef();
                f.shape = ps;
                f.density = 1f;
                f.friction = 0.3f;
                body.createFixture(f);
            }
            body.setLinearVelocity(new Vec2(i * 0.1f, 0f));
        }

        for (int step = 0; step < 600; step++) {
            world.step(1f / 60f, 6, 2);
        }

        System.out.println("bodies=" + world.getBodyCount());
        Body b = world.getBodyList();
        while (b != null) {
            Vec2 p = b.getPosition();
            System.out.println(b.getType() + " x=" + p.x + " y=" + p.y + " angle=" + b.getAngle());
            b = b.getNext();
        }
        System.out.println("contacts=" + world.getContactCount());
    }
}
