<p align="center">
  <a href="PROJECT_STORY_EN.md"><img src="../data/countryflags/GB.png" width="40" height="20" alt="English"> <strong>English</strong></a>
  &nbsp;&nbsp;
  <a href="PROJECT_STORY_TR.md"><img src="../data/countryflags/TR.png" width="40" height="20" alt="Türkçe"> <strong>Türkçe</strong></a>
  &nbsp;&nbsp;
  <a href="PROJECT_STORY_RU.md"><img src="../data/countryflags/RU.png" width="40" height="20" alt="Русский"> <strong>Русский</strong></a>
</p>

# Why I built this project

As a mathematics student, I often ask myself whether being able to use a topic in an exam means I really understand it. I can define a vector, differentiate an expression or calculate a matrix product. But what happens when I put those tools into a system that keeps changing? Can I build something with them in a world that has uncertainty, does not wait for me and occasionally disagrees with my model?

That is what I wanted to explore here. Rather than following a prepared problem to its answer, I wanted a setting where defining the problem was part of the work. A two-dimensional game gave me something concrete. There is a character on screen, a few surfaces and apparently simple movements. Asking “what happens a little later?” reveals much more interesting problems behind that simple picture.

I did not write a game engine from scratch. I used the physics and software foundation provided by DDNet and its predecessors. That distinction matters to me. My learning project is about understanding an existing system, adding computational layers and investigating how those layers can coexist with a real-time application. I do not want to confuse the work of the people who built the foundation with my own additions.

## From formulas to behavior

Predicting a character's future position initially sounds straightforward: add velocity to position, then acceleration to velocity. Up to a point, it is. But then the character touches a surface, a rope becomes taut, a movement state changes or another entity interacts with it. Different parts of the system begin following different rules.

One important lesson was not to treat every problem as a single smooth function. This world has discrete time and state transitions. An expression that described the previous tick can enter a different branch on the next one. Collisions and contacts show why a model containing only position is insufficient. Without knowing the state, I cannot reliably calculate what comes next.

Calling the project only an application of linear algebra would therefore be incomplete. Linear algebra has concrete uses here, but computational geometry, numerical methods, graph search and constrained decisions are equally important. Sometimes a dot product is more decisive than a large matrix calculation. Sometimes the problem is not the expression at all, but an omission in the model using it.

## More than one possible future

The question that really interested me came after calculating the result of one movement: what would have happened if I had done something else?

Answering it requires advancing candidate input sequences in simulations separated from the live world. Each candidate creates a different future for position and velocity. The crucial detail is that trying a future must not change the real one. A copy that inadvertently shares links with another copy creates a reliability problem even if its output looks reasonable. World ownership and copy relationships are therefore not merely C++ details; they are part of the validity of the experiment.

Those possible futures then need an evaluation. Choosing the action that gets closest to the destination is not sufficient. It may leave the character moving quickly toward a hazard. The least active option can look safe while erasing the user's intention to move. I had to describe “good behavior” using more than one criterion.

Terminal position error, velocity direction, time in hazardous regions, available movement resources and deviation from user input meet in the same assessment. Changing their weights changes the behavior. That taught me that optimization is not just finding a minimum: the quantity I choose to minimize expresses the behavior I actually want. Optimizing a poorly defined objective very effectively can still produce a poor result.

The state at the end of a plan introduced another important distinction. Getting through a short simulation without failure does not mean there is room to continue. If failure lies just beyond the horizon, reporting only success within that horizon is misleading. I therefore also needed to consider continuation and where momentum carries the character. This does not reveal the whole future; it is a more honest way to address a blind spot created by a finite horizon.

## The same mathematics, different numerical reliability

Working on trajectory equations made the difference between a solution on paper and one on a computer particularly visible. Solving a quadratic equation is familiar. With very small curvature, nearly vertical motion or subtraction between nearby numbers, however, writing the usual formula is not enough.

A denominator approaching zero needs a separate case rather than remaining in the general one. A negative discriminant should mean admitting that the model has no solution for that point. A calculated root must also represent a positive travel time rather than a physically irrelevant answer.

Rationalizing some expressions was especially instructive. Two algebraically equivalent forms can have different reliability in floating-point arithmetic. Numerical analysis is not simply about keeping more decimal places. How I organize the calculation also determines the information I retain.

An analytical solution is not the end of the process either. A trajectory reaching a point in an equation does not necessarily pass through the map. Intersection and collision checks have to bring geometry and the calculated result together. That is how I can ask whether calculations that are individually reasonable remain meaningful when combined.

## The shortest route and an executable route

Adding route search was another task that appeared simple until the details mattered. Connect neighboring cells on a map and search toward the destination. But a character is not a point that slides freely over a grid. Some directions are easier, some transitions are more expensive and some diagonal connections are impossible because the character has a physical size.

Putting only distance into the cost is therefore insufficient. The graph's edges need a physical interpretation. The heuristic used by A* must be consistent with the cost model. Passing through the corner between two nearby empty spaces does not establish that the character can actually fit.

I am not presenting this as a unique invention. A*, cost functions and geometric tests are established methods. What mattered to me was combining them while respecting their assumptions, then finding which assumption explained a concrete failure. Knowing the name of a method and placing it inside a changing physical system are different experiences.

## Trying to build a learning system

The learning part asks a different question from calculating the next action with explicit rules: can a policy acquire useful behavior from experience?

Linear algebra is directly present in those calculations. An observation vector is multiplied by weights, a bias is added, a nonlinear activation is applied and the result feeds separate decision heads. The current small network uses 132 observation inputs and a hidden layer of 24 units. Those numbers describe an experimental balance between computational cost and representational capacity, not an attempt to claim a large model.

But code that updates weights is not proof that learning is working well. When rewards arrive, how penalties are defined, exploration behavior and evaluation conditions all change the result. Reaching a destination by chance many times does not establish consistent mastery. Repeatedly restoring a record that performed well once may also fail to improve learning: rolling back accumulated optimization state can prevent progress.

That is why the latest training checkpoint and the best evaluated checkpoint need different meanings. Preventing evaluation runs from contributing gradients is part of the same reasoning. If I leak training success into evaluation, I can end up showing myself a result that looks better than it is.

This part remains experimental. Consistency on long unseen courses, generalization between tasks and the cost of learning are not completed problems. The presence of learning code is not equivalent to having solved general game playing.

## Finishing on time is part of the problem

I did not think of performance only as keeping the frame rate high. When a decision system is late, its answer can become less relevant. Time is not an ornament outside the mathematical model; it helps determine whether the application is useful.

I also learned that reducing the number of candidates should not be the automatic first response to every slowdown. Looking for repeated work is often more informative. Is the same state being prepared unnecessarily? Is an inactive timer taking the expensive path too? Can a prepared result be reused? Are the data suitable for processing together?

SIMD can help compare several data elements at once. But here too, skipping an inactive element differs from skipping a necessary state transition. Acceleration should not silently transform the system into a different one. I try to keep the observation “this is faster” attached to the question “does it still answer the same question correctly?”

## How I want to share the work

The project includes automation and components that affect interactions with other players. I recognize that these can change someone else's competitive experience. Developing them while learning mathematics does not automatically make every use appropriate. I therefore do not want to present the project as the official client or make its effects disappear behind technical language. The rules of the environment and other people's consent matter.

What I want to show through open-source publication is not “I built a perfect system.” I want to show how I modeled a problem, what information I used, where I relied on approximations and which limitations remain. A reviewer may disagree with my conclusion, but should be able to follow the route to it and compare the claim with the code.

I used existing libraries, open-source projects and AI-assisted tools during development. Rather than pretending those contributions do not exist, I want to distinguish my own area of work. Meaningful evaluation should rest on explainable methods, reproducible tests and clearly bounded results rather than impressive language.

As a mathematics student, the most valuable outcome I wanted was to see how topics I thought I understood behave inside an actual application. Sometimes the result was a formula, sometimes a data structure and sometimes the need to abandon an assumption I had considered correct. For me, that is where mathematics and software meet: turning an abstract idea into something that runs while also learning under which conditions I can defend it.
