import org.springframework.context.annotation.AnnotationConfigApplicationContext;
import org.springframework.context.annotation.Bean;
import org.springframework.context.annotation.Configuration;
import org.springframework.core.env.Environment;
import org.springframework.util.StringUtils;

@Configuration
public class SpringProbe {
    static class Service {
        private final String name;
        Service(String name) { this.name = name; }
        String name() { return name; }
    }

    @Bean
    Service service() {
        return new Service("jc");
    }

    public static void main(String[] args) {
        AnnotationConfigApplicationContext ctx = new AnnotationConfigApplicationContext(SpringProbe.class);
        Service service = ctx.getBean(Service.class);
        Environment env = ctx.getEnvironment();
        String[] names = ctx.getBeanDefinitionNames();
        System.out.println(service.name() + StringUtils.hasText(names[0]) + env.getActiveProfiles().length);
        ctx.close();
    }
}
