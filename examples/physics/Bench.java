import org.jbox2d.collision.shapes.PolygonShape;
import org.jbox2d.common.Vec2;
import org.jbox2d.dynamics.*;

public class Bench {
    public static void main(String[] args) {
        World world = new World(new Vec2(0f, -10f));
        BodyDef groundDef = new BodyDef();
        groundDef.position.set(0f, -1f);
        Body ground = world.createBody(groundDef);
        PolygonShape groundShape = new PolygonShape();
        groundShape.setAsBox(200f, 1f);
        FixtureDef gfd = new FixtureDef();
        gfd.shape = groundShape;
        gfd.density = 0f;
        ground.createFixture(gfd);

        int n = 800;
        for (int i = 0; i < n; i++) {
            BodyDef bd = new BodyDef();
            bd.type = BodyType.DYNAMIC;
            bd.position.set((i % 40) * 0.8f - 16f, 2f + (i / 40) * 0.8f);
            Body body = world.createBody(bd);
            PolygonShape ps = new PolygonShape();
            ps.setAsBox(0.3f, 0.3f);
            FixtureDef f = new FixtureDef();
            f.shape = ps;
            f.density = 1f;
            f.friction = 0.4f;
            body.createFixture(f);
        }
        for (int step = 0; step < 900; step++) world.step(1f / 60f, 6, 2);
        double sum = 0;
        for (Body b = world.getBodyList(); b != null; b = b.getNext()) {
            Vec2 p = b.getPosition();
            sum += p.x + p.y * 3.0;
        }
        System.out.println("bodies=" + world.getBodyCount() + " contacts=" + world.getContactCount());
        System.out.println("checksum=" + sum);
    }
}
